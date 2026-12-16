#pragma once

#include "darkstar/platform/Step.h"

#include <cstdint>
#include <x86intrin.h>

namespace darkstar::platform {

class Clock {
public:
    [[nodiscard]] Ticks now() const noexcept { return __rdtsc(); }
    [[nodiscard]] std::uint64_t ticks_per_second() const noexcept { return ticks_per_second_; }

private:
    friend class Machine;
    explicit Clock(std::uint64_t ticks_per_second) noexcept
        : ticks_per_second_(ticks_per_second) {}

    std::uint64_t ticks_per_second_;
};

// Counter rate against CLOCK_MONOTONIC, measured once. The first call takes 20 ms.
std::uint64_t measured_ticks_per_second();

}  // namespace darkstar::platform
