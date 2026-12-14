#include "darkstar/platform/Random.h"
#include "darkstar/testkit/Property.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <set>
#include <tuple>

namespace darkstar::platform {
namespace {

TEST(Random, SplitMixKnownValues) {
    // Reference outputs of Vigna's splitmix64.c: state 0, then state 0 plus one gamma step.
    EXPECT_EQ(splitmix64(0), 0xe220a8397b1dcdafULL);
    EXPECT_EQ(splitmix64(0x9e3779b97f4a7c15ULL), 0x6e789e6aa1b965f4ULL);
    EXPECT_EQ(splitmix64(1), 0x910a2dec89025cc1ULL);
}

TEST(Random, DrawsDependOnlyOnTheirKey) {
    std::set<std::uint64_t> seen;
    for (std::uint64_t entity = 0; entity < 10; ++entity) {
        for (std::uint64_t index = 0; index < 1000; ++index) {
            seen.insert(draw(7, Stream::link, entity, index));
        }
    }
    EXPECT_EQ(seen.size(), 10'000U);
    EXPECT_NE(draw(7, Stream::link, 3, 5), draw(7, Stream::disk, 3, 5));
    EXPECT_NE(draw(7, Stream::link, 3, 5), draw(8, Stream::link, 3, 5));
    EXPECT_EQ(draw(7, Stream::link, 3, 5), draw(7, Stream::link, 3, 5));
}

TEST(Random, BelowEnds) {
    EXPECT_EQ(below(0, 10), 0U);
    EXPECT_EQ(below(~0ULL, 10), 9U);
    EXPECT_EQ(below(~0ULL, 1), 0U);
}

DARKSTAR_PROPERTY(Random, BelowStaysInRange,
                  testkit::tuples(testkit::integers(0, INT64_MAX), testkit::integers(1, INT64_MAX)),
                  [](const std::tuple<std::int64_t, std::int64_t>& t) {
                      const auto value = static_cast<std::uint64_t>(std::get<0>(t)) * 2 + 1;
                      const auto bound = static_cast<std::uint64_t>(std::get<1>(t));
                      return below(value, bound) < bound;
                  })

}  // namespace
}  // namespace darkstar::platform
