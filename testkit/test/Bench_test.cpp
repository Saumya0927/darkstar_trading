#include "darkstar/testkit/Bench.h"

#include <gtest/gtest.h>

#include <cmath>
#include <numeric>
#include <vector>

namespace darkstar::testkit {
namespace {

std::vector<double> one_to(std::size_t n) {
    std::vector<double> v(n);
    std::iota(v.begin(), v.end(), 1.0);
    return v;
}

// With too few samples a tail percentile is only the maximum or near it, so it is not reported.
TEST(Bench, TailNeedsEnoughSamples) {
    EXPECT_TRUE(std::isnan(tail_percentile(one_to(99), 0.99)));
    EXPECT_TRUE(std::isnan(tail_percentile(one_to(999), 0.999)));
    EXPECT_TRUE(std::isnan(tail_percentile(one_to(20), 0.999)));
    EXPECT_EQ(tail_percentile(one_to(100), 0.99), 99.0);
    EXPECT_EQ(tail_percentile(one_to(1000), 0.999), 999.0);
    EXPECT_EQ(tail_percentile(one_to(5), 0.5), 3.0);
}

}  // namespace
}  // namespace darkstar::testkit
