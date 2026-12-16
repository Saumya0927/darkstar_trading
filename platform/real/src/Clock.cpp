#include "darkstar/platform/Clock.h"

#include <ctime>

namespace darkstar::platform {
namespace {

std::int64_t monotonic_ns() noexcept {
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1'000'000'000LL + ts.tv_nsec;
}

struct Reading {
    Ticks ticks;
    std::int64_t ns;
};

// A counter reading paired with a CLOCK_MONOTONIC reading, taken between two counter reads; the
// narrowest of 16 tries, so a preemption between the two reads cannot skew the pair.
Reading bracketed() noexcept {
    Reading best{0, 0};
    Ticks narrowest = ~Ticks{0};
    for (int i = 0; i < 16; ++i) {
        const Ticks before = __rdtsc();
        const std::int64_t ns = monotonic_ns();
        const Ticks after = __rdtsc();
        if (after - before < narrowest) {
            narrowest = after - before;
            best = Reading{before + (after - before) / 2, ns};
        }
    }
    return best;
}

constexpr std::int64_t calibration_ns = 20'000'000;

std::uint64_t measure() noexcept {
    const Reading start = bracketed();
    for (std::int64_t left = calibration_ns; left > 0; left = calibration_ns - (monotonic_ns() - start.ns)) {
        const timespec pause{.tv_sec = 0, .tv_nsec = left};
        nanosleep(&pause, nullptr);
    }
    const Reading end = bracketed();
    return static_cast<std::uint64_t>(static_cast<unsigned __int128>(end.ticks - start.ticks) *
                                      1'000'000'000U / static_cast<unsigned __int128>(end.ns - start.ns));
}

}  // namespace

std::uint64_t measured_ticks_per_second() {
    static const std::uint64_t rate = measure();
    return rate;
}

}  // namespace darkstar::platform
