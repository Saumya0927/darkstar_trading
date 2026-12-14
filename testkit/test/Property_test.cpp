#include "darkstar/testkit/Generators.h"
#include "darkstar/testkit/Property.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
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

// Candidates are built one at a time, in the same order the shrinker has always tried them:
// delete 8, 4, 2 and 1 choices at each place, then per choice set it to 0, halve it, subtract 1.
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
        if (choices[i] > 1) {
            edit[i] = choices[i] / 2;
            expected.push_back(edit);
        }
        edit[i] = choices[i] - 1;
        expected.push_back(edit);
    }
    ASSERT_EQ(shrink_candidate_count(choices.size()), 3U + 7U + 9U + 10U + 30U);
    std::vector<std::vector<std::uint64_t>> made;
    std::vector<std::uint64_t> buffer;
    for (std::size_t k = 0; k < shrink_candidate_count(choices.size()); ++k) {
        if (make_shrink_candidate(choices, k, buffer)) {
            made.push_back(buffer);
        }
    }
    EXPECT_EQ(made, expected);
    EXPECT_EQ(shrink_candidate_count(0), 0U);
    EXPECT_EQ(shrink_candidate_count(1), 1U + 3U);
}

// A failing input of a few hundred choices shrinks in a few seconds at most, even in a sanitizer
// build.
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
