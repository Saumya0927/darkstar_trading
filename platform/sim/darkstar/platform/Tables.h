#pragma once

#include <cstdint>
#include <span>

namespace darkstar::platform {

// A long tailed distribution as points of its inverse: at ppb parts per billion of the draws,
// the value. Integer tables, because the C library's exp and log depend on the processor.
struct QuantilePoint {
    std::uint32_t ppb;
    std::int64_t value;
};

// Linear between points; ppb in [0, 1,000,000,000).
std::int64_t quantile(std::span<const QuantilePoint> table, std::uint64_t ppb) noexcept;

// A draw from the 64 bit random value as parts per billion.
std::uint64_t to_ppb(std::uint64_t random) noexcept;

std::span<const QuantilePoint> link_delay_ns() noexcept;  // one way link delay
std::span<const QuantilePoint> flush_ns() noexcept;       // a small durable write
std::span<const QuantilePoint> freeze_ns() noexcept;      // a core's freeze length
std::span<const QuantilePoint> freeze_gap_ns() noexcept;  // time between freezes on a core

}  // namespace darkstar::platform
