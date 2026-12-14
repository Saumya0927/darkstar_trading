#pragma once

#include <cstdint>
#include <x86intrin.h>

namespace darkstar::testkit {

// lfence, rdtsc, lfence to start and rdtscp, lfence to stop, so the timed code can neither begin
// before the first reading nor run past the second.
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

double ticks_to_ns(std::uint64_t ticks) noexcept;  // at the rate the real clock measured

}  // namespace darkstar::testkit
