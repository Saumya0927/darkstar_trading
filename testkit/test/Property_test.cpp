#include "darkstar/testkit/Generators.h"
#include "darkstar/testkit/Property.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numeric>
#include <vector>

namespace darkstar::testkit {
namespace {

bool sums_below_100(const std::vector<std::int64_t>& v) {
    return std::accumulate(v.begin(), v.end(), std::int64_t{0}) < 100;
}

TEST(Property, FindsAndShrinksToSmallest) {
    const auto failure = find_failure(1, 1000, vectors(integers(0, 1000), 50), sums_below_100);
    ASSERT_TRUE(failure.has_value());
    EXPECT_EQ(failure.value_or(std::vector<std::int64_t>{}), std::vector<std::int64_t>{100});
}

TEST(Property, ShrinkIsDeterministicForASeed) {
    const auto first = find_failure(7, 1000, vectors(integers(-1000, 1000), 50), sums_below_100);
    const auto second = find_failure(7, 1000, vectors(integers(-1000, 1000), 50), sums_below_100);
    ASSERT_TRUE(first);
    EXPECT_EQ(first, second);
}

TEST(Property, CandidatesComeOneAtATimeInOrder) {
    const std::vector<std::uint64_t> choices{5, 0, 1, 9, 2, 0, 3, 4, 7, 1};
    std::vector<std::vector<std::uint64_t>> expected;
    for (const std::size_t block : {8U, 4U, 2U, 1U}) {
        for (std::size_t i = 0; i + block <= choices.size(); ++i) {
            auto shorter = choices;
            shorter.erase(shorter.begin() + static_cast<std::ptrdiff_t>(i),
                          shorter.begin() + static_cast<std::ptrdiff_t>(i + block));
            expected.push_back(shorter);
        }
    }
    for (std::size_t i = 0; i < choices.size(); ++i) {
        if (choices[i] == 0) {
            continue;
        }
        auto edit = choices;
        edit[i] = 0;
        expected.push_back(edit);
        for (int power = 63; power >= 0; --power) {
            const std::uint64_t step = std::uint64_t{1} << power;
            if (step < choices[i]) {
                edit[i] = choices[i] - step;
                expected.push_back(edit);
            }
        }
    }
    // Blocks of 8, 4, 2 and 1 fit at 3, 7, 9 and 10 places, then 65 value edits per choice
    ASSERT_EQ(shrink_candidate_count(choices.size()), 3U + 7U + 9U + 10U + 650U);
    std::vector<std::vector<std::uint64_t>> made;
    std::vector<std::uint64_t> buffer;
    for (std::size_t k = 0; k < shrink_candidate_count(choices.size()); ++k) {
        if (make_shrink_candidate(choices, k, buffer)) {
            made.push_back(buffer);
        }
    }
    EXPECT_EQ(made, expected);
    EXPECT_EQ(shrink_candidate_count(0), 0U);
    EXPECT_EQ(shrink_candidate_count(1), 1U + 65U);
}

// The 10 s bound leaves room for slow sanitizer builds.
TEST(Property, LargeInputsShrinkQuickly) {
    const auto start = std::chrono::steady_clock::now();
    const auto failure = find_failure(3, 1000, bytes(300), [](const std::vector<std::byte>& v) {
        return v.size() < 150;
    });
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    ASSERT_TRUE(failure.has_value());
    EXPECT_EQ(failure.value_or(std::vector<std::byte>{}).size(), 150U);
    EXPECT_LT(seconds, 10.0);
}

// Halving overshoots below the threshold so without bigger steps the last stretch is walked one value at a time
TEST(Property, LargeIntegersShrinkInFewSteps) {
    constexpr std::int64_t call_limit = 10'000;
    std::int64_t calls = 0;
    const auto everything = integers(0, std::numeric_limits<std::int64_t>::max());
    const auto failure = find_failure(5, 1000, everything, [&](std::int64_t v) {
        // Past the limit the property passes so a slow shrinker stops and the count catches it
        return ++calls > call_limit || v < 100'000'000;
    });
    ASSERT_TRUE(failure.has_value());
    EXPECT_EQ(failure.value_or(0), 100'000'000);
    EXPECT_LE(calls, call_limit);
}

TEST(Property, PassingPropertyRunsAllCases) {
    int cases = 0;
    const auto failure = find_failure(3, 1000, integers(-5, 5), [&](std::int64_t v) {
        ++cases;
        return v >= -5 && v <= 5;
    });
    EXPECT_FALSE(failure);
    EXPECT_EQ(cases, 1000);
}

TEST(Property, SimplerChoicesGiveSimplerIntegers) {
    const std::vector<std::uint64_t> zero{0};
    Source source(zero);
    EXPECT_EQ(integers(-7, 9).generate(source), 0);
    const std::vector<std::uint64_t> one{0};
    Source positive(one);
    EXPECT_EQ(integers(3, 9).generate(positive), 3);
    Source negative(one);
    EXPECT_EQ(integers(-9, -3).generate(negative), -3);
}

TEST(Property, ReplayedChoicesAreClampedAndRunOutAsZero) {
    const std::vector<std::uint64_t> choices{500};
    Source source(choices);
    EXPECT_EQ(source.draw(10), 9U);
    EXPECT_EQ(source.draw(10), 0U);
}

DARKSTAR_PROPERTY(Property, IntegersStayInRange, integers(-5, 5),
                  [](std::int64_t v) { return v >= -5 && v <= 5; })

DARKSTAR_PROPERTY(Property, VectorsRespectTheirLimit, vectors(integers(0, 9), 12),
                  [](const std::vector<std::int64_t>& v) { return v.size() <= 12; })

}  // namespace
}  // namespace darkstar::testkit
