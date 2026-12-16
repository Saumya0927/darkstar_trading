#pragma once

#include <cstdint>
#include <x86intrin.h>

namespace darkstar::testkit {

// Fenced so the timed code can't start before ticks_start reads or still run when ticks_stop does.
inline std::uint64_t ticks_start() noexcept {
    _mm_lfence();
    const std::uint64_t t = __rdtsc();
    _mm_lfence();
    return t;
}

inline std::uint64_t ticks_stop() noexcept {
    unsigned core = 0;
    const std::uint64_t t = __rdtscp(&core);
    _mm_lfence();
    return t;
}

double ticks_to_ns(std::uint64_t ticks) noexcept;  // at the TSC rate measured once per process

}  // namespace darkstar::testkit
