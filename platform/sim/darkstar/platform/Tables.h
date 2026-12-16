#pragma once

#include <cstdint>
#include <span>

namespace darkstar::platform {

// A quantile table point: ppb parts per billion of draws fall at or below value. Tables hold
// integers because libm's exp and log can differ between processors, which would break replay.
struct QuantilePoint {
    std::uint32_t ppb;
    std::int64_t value;
};

// Interpolates linearly between points. ppb must be in [0, 1,000,000,000).
std::int64_t quantile(std::span<const QuantilePoint> table, std::uint64_t ppb) noexcept;

// Maps a 64 bit random value to parts per billion.
std::uint64_t to_ppb(std::uint64_t random) noexcept;

std::span<const QuantilePoint> link_delay_ns() noexcept;  // one way link delay
std::span<const QuantilePoint> flush_ns() noexcept;       // a small durable write
std::span<const QuantilePoint> freeze_ns() noexcept;      // a core's freeze length
std::span<const QuantilePoint> freeze_gap_ns() noexcept;  // time between freezes on a core

}  // namespace darkstar::platform
