#pragma once

#include <cstdint>

namespace darkstar::platform {

// Steele, Lea, and Flood's SplitMix64 finalizer applied to one state value
constexpr std::uint64_t splitmix64(std::uint64_t z) noexcept {
    z += 0x9e3779b97f4a7c15ULL;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

// Each draw is keyed by (seed, stream, entity, index), so adding one never changes another.
enum class Stream : std::uint8_t {
    scheduler = 1,
    link = 2,
    disk = 3,
    fault_plan = 4,
    market_data = 5,
    machine = 6,
    clock = 7,
    freeze = 8,
    property = 9,
};

constexpr std::uint64_t draw(std::uint64_t seed, Stream stream, std::uint64_t entity,
                             std::uint64_t index) noexcept {
    return splitmix64(splitmix64(splitmix64(splitmix64(seed) ^ static_cast<std::uint64_t>(stream)) ^
                                 entity) ^
                      index);
}

// A value in [0, bound) from a 64 bit draw by multiplying and keeping the high half
constexpr std::uint64_t below(std::uint64_t value, std::uint64_t bound) noexcept {
    return static_cast<std::uint64_t>((static_cast<unsigned __int128>(value) * bound) >> 64);
}

}  // namespace darkstar::platform
