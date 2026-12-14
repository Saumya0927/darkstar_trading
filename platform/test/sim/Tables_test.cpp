#include "darkstar/platform/Random.h"
#include "darkstar/platform/Tables.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <vector>

namespace darkstar::platform {
namespace {

std::vector<std::int64_t> draws(std::span<const QuantilePoint> table, Stream stream, int n) {
    std::vector<std::int64_t> out;
    out.reserve(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i) {
        out.push_back(quantile(table, to_ppb(draw(1, stream, 0, static_cast<std::uint64_t>(i)))));
    }
    std::sort(out.begin(), out.end());
    return out;
}

std::int64_t at(const std::vector<std::int64_t>& sorted, double p) {
    return sorted[static_cast<std::size_t>(p * static_cast<double>(sorted.size() - 1))];
}

TEST(Tables, FlushTimesMatchTheMeasuredDisk) {
    const auto times = draws(flush_ns(), Stream::disk, 100'000);
    EXPECT_GE(at(times, 0.5), 2'000'000);
    EXPECT_LE(at(times, 0.5), 2'200'000);
    EXPECT_GE(at(times, 0.99), 3'000'000);
    EXPECT_LE(at(times, 0.99), 3'600'000);
    EXPECT_LE(times.back(), 7'300'000);
}

TEST(Tables, FreezesMatchTheMeasuredMachine) {
    // 1,332 simulated minutes of one core, the span the freezes were measured over.
    std::vector<std::int64_t> longest;
    std::uint64_t index = 0;
    std::int64_t overall = 0;
    std::uint64_t freezes = 0;
    for (int minute = 0; minute < 1332; ++minute) {
        std::int64_t t = 0;
        std::int64_t worst = 0;
        for (;;) {
            t += quantile(freeze_gap_ns(), to_ppb(draw(5, Stream::freeze, 0, index++)));
            if (t >= 60'000'000'000LL) {
                break;
            }
            const std::int64_t length = quantile(freeze_ns(), to_ppb(draw(5, Stream::freeze, 1, index++)));
            worst = std::max(worst, length);
            ++freezes;
        }
        longest.push_back(worst);
        overall = std::max(overall, worst);
    }
    std::sort(longest.begin(), longest.end());
    EXPECT_GE(at(longest, 0.5), 200'000);
    EXPECT_LE(at(longest, 0.5), 290'000);
    EXPECT_GE(at(longest, 0.99), 1'800'000);
    EXPECT_LE(at(longest, 0.99), 3'500'000);
    const auto five_ms = std::count_if(longest.begin(), longest.end(),
                                       [](std::int64_t v) { return v >= 5'000'000; });
    EXPECT_GE(five_ms, 1);
    EXPECT_LE(five_ms, 12);
    EXPECT_LE(overall, 26'500'000);
    const double per_second = static_cast<double>(freezes) / (1332.0 * 60.0);
    EXPECT_NEAR(per_second, 66.0, 66.0 * 0.02);
}

TEST(Tables, LinkDelayRange) {
    const auto delays = draws(link_delay_ns(), Stream::link, 100'000);
    EXPECT_GE(delays.front(), 5'000);
    EXPECT_LE(delays.back(), 1'000'000);
    EXPECT_LT(at(delays, 0.5), 15'000);
}

TEST(Tables, QuantileEndsAndMiddle) {
    EXPECT_EQ(quantile(flush_ns(), 0), 1'800'000);
    EXPECT_EQ(quantile(flush_ns(), 500'000'000), 2'100'000);
    EXPECT_EQ(quantile(flush_ns(), 250'000'000), 1'950'000);
    EXPECT_EQ(quantile(flush_ns(), 999'999'999), 7'299'977);
}

}  // namespace
}  // namespace darkstar::platform
