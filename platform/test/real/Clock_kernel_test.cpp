#include "darkstar/platform/Clock.h"
#include "darkstar/platform/Machine.h"

#include <gtest/gtest.h>

#include <ctime>
#include <x86intrin.h>

namespace darkstar::platform {
namespace {

std::int64_t monotonic_ns() {
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1'000'000'000LL + ts.tv_nsec;
}

TEST(ClockKernel, RateMatchesMonotonicWithinOneHundredthPercent) {
    Machine machine{CorePlan{}};
    const std::uint64_t rate = machine.clock().ticks_per_second();
    const std::int64_t start_ns = monotonic_ns();
    const Ticks start = __rdtsc();
    while (monotonic_ns() - start_ns < 1'000'000'000LL) {
    }
    const Ticks end = __rdtsc();
    const std::int64_t end_ns = monotonic_ns();
    const double measured = static_cast<double>(end - start) * 1e9 /
                            static_cast<double>(end_ns - start_ns);
    EXPECT_NEAR(static_cast<double>(rate), measured, measured * 1e-4);
}

TEST(ClockKernel, NowIsTheCounter) {
    Machine machine{CorePlan{}};
    const Ticks before = __rdtsc();
    const Ticks now = machine.clock().now();
    const Ticks after = __rdtsc();
    EXPECT_LE(before, now);
    EXPECT_LE(now, after);
}

}  // namespace
}  // namespace darkstar::platform
