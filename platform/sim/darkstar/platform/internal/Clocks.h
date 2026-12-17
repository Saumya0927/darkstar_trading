#pragma once

#include "darkstar/platform/Step.h"

#include <cstdint>

namespace darkstar::platform {

// One simulated machine's counter and realtime clock as functions of simulated time
class MachineClock {
public:
    // The counter rate measured on an 8 core Xeon Platinum 8260 VM
    static constexpr std::uint64_t nominal_ticks_per_second = 2'394'400'000;

    MachineClock(std::uint64_t seed, std::uint32_t machine_index, std::int64_t realtime_start_ns) noexcept;

    Ticks counter_at(std::int64_t time_ns) const noexcept;    // rounds down
    std::int64_t time_of(Ticks counter) const noexcept;       // the first time it reaches counter
    std::int64_t kernel_time_at(std::int64_t time_ns) const noexcept;  // CLOCK_REALTIME ns
    void restart(std::uint64_t seed, std::uint64_t restart_index, std::int64_t now_ns) noexcept;
    std::uint64_t rate() const noexcept { return rate_; }

private:
    std::uint32_t machine_;
    std::uint64_t rate_;          // counter ticks per second of simulated time
    std::uint64_t offset_;        // counter value at base_ns_
    std::int64_t base_ns_ = 0;    // simulated time the counter last started
    std::int64_t realtime_ns_;    // realtime clock at simulated time 0
};

}  // namespace darkstar::platform
