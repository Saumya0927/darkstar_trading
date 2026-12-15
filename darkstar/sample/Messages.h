#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace darkstar::sample {

struct Ping {
    std::uint64_t sequence;
    std::uint64_t sent;

    bool operator==(const Ping&) const = default;
};

struct Record {
    std::uint64_t sequence;
    std::uint64_t sent;
    std::uint64_t arrived;

    bool operator==(const Record&) const= default;
};

std::array<std::byte, 16> encode_ping(const Ping& ping);
std::optional<Ping> decode_ping(std::span<const std::byte> bytes);

std::array<std::byte, 24> encode_record(const Record& record);
std::optional<Record> decode_record(std::span<const std::byte> bytes);

} // namespace darkstar::sample
