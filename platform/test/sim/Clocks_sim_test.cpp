#include "darkstar/platform/internal/Clocks.h"
#include "darkstar/platform/World.h"
#include "darkstar/testkit/Generators.h"
#include "darkstar/testkit/Property.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <tuple>

namespace darkstar::platform {
namespace {

constexpr std::int64_t start_ns = WorldConfig{}.realtime_start_ns;

using testkit::integers;
using testkit::tuples;
constexpr std::int64_t hour_ns = 3'600'000'000'000LL;

DARKSTAR_PROPERTY(Clocks, CounterNeverRunsBackward,
                  tuples(integers(0, 1'000'000), integers(0, hour_ns), integers(0, hour_ns)),
                  [](const std::tuple<std::int64_t, std::int64_t, std::int64_t>& t) {
                      const MachineClock clock(static_cast<std::uint64_t>(std::get<0>(t)), 0, start_ns);
                      const auto [a, b] = std::minmax(std::get<1>(t), std::get<2>(t));
                      return clock.counter_at(a) <= clock.counter_at(b);
                  })

DARKSTAR_PROPERTY(Clocks, WakeTimeRoundsUp,
                  tuples(integers(0, 1'000'000), integers(0, 10'000'000'000'000LL)),
                  [](const std::tuple<std::int64_t, std::int64_t>& t) {
                      const MachineClock clock(static_cast<std::uint64_t>(std::get<0>(t)), 1, start_ns);
                      const Ticks wanted = clock.counter_at(0) + static_cast<Ticks>(std::get<1>(t));
                      const std::int64_t when = clock.time_of(wanted);
                      return clock.counter_at(when) >= wanted &&
                             (when == 0 || clock.counter_at(when - 1) < wanted);
                  })

TEST(Clocks, TicksPerSecondIsNominal) {
    EXPECT_EQ(MachineClock::nominal_ticks_per_second, 2'394'400'000U);
}

TEST(Clocks, RateShares) {
    int close = 0, within_one_percent = 0, wide = 0;
    double largest = 1.0;
    for (std::uint64_t seed = 0; seed < 10'000; ++seed) {
        std::uint64_t lo = ~0ULL, hi = 0;
        for (std::uint32_t m = 0; m < 3; ++m) {
            const std::uint64_t r = MachineClock(seed, m, start_ns).rate();
            lo = std::min(lo, r);
            hi = std::max(hi, r);
        }
        const double ratio = static_cast<double>(hi) / static_cast<double>(lo);
        largest = std::max(largest, ratio);
        if (ratio <= 1.00001) {
            ++close;
        } else if (ratio <= 1.01) {
            ++within_one_percent;
        } else {
            ++wide;
        }
    }
    EXPECT_NEAR(close / 100.0, 90.0, 1.0);
    EXPECT_NEAR(within_one_percent / 100.0, 8.0, 1.0);
    EXPECT_NEAR(wide / 100.0, 2.0, 1.0);
    EXPECT_LT(largest, 1.9);
}

TEST(Clocks, RestartStartsLow) {
    MachineClock clock(42, 0, start_ns);
    const std::int64_t at = 5 * hour_ns;
    clock.restart(42, 0, at);
    EXPECT_LT(clock.counter_at(at), 1ULL << 44);
    EXPECT_LE(clock.counter_at(at), clock.counter_at(at + 1'000'000));
}

TEST(Clocks, KernelTimeContinuesAcrossRestart) {
    MachineClock clock(42, 0, start_ns);
    const std::int64_t at = 5 * hour_ns;
    const std::int64_t before = clock.kernel_time_at(at);
    clock.restart(42, 0, at);
    EXPECT_EQ(clock.kernel_time_at(at), before);
    EXPECT_GT(clock.kernel_time_at(at), start_ns - 1'000'000);
}

TEST(Clocks, RealtimeStartsAtConfiguredTime) {
    constexpr std::int64_t close_ns = 1'580'418'000LL * 1'000'000'000LL;  // 16:00:00 New York time
    for (std::uint64_t seed = 0; seed < 100; ++seed) {
        const MachineClock at_close(seed, 0, close_ns);
        ASSERT_LE(at_close.kernel_time_at(0) - close_ns, 1'000'000) << "seed " << seed;
        ASSERT_GE(at_close.kernel_time_at(0) - close_ns, -1'000'000) << "seed " << seed;
    }
    EXPECT_EQ(WorldConfig{}.realtime_start_ns, 1'580'394'480LL * 1'000'000'000LL);  // 09:28:00 New York time
}

TEST(Clocks, KernelTimeRunsAtTheMachinesRate) {
    for (std::uint64_t seed = 0; seed < 1000; ++seed) {
        const MachineClock clock(seed, 2, start_ns);
        const std::int64_t t1 = 3 * hour_ns;
        const std::int64_t t2 = t1 + 7'000'000'000LL;
        const auto expected = static_cast<std::int64_t>(static_cast<__int128>(t2 - t1) * clock.rate() /
                                                        MachineClock::nominal_ticks_per_second);
        const std::int64_t elapsed = clock.kernel_time_at(t2) - clock.kernel_time_at(t1);
        ASSERT_LE(elapsed - expected, 1) << "seed " << seed;
        ASSERT_GE(elapsed - expected, -1) << "seed " << seed;
    }
}

}  // namespace
}  // namespace darkstar::platform
