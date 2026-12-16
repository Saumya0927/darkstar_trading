#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace darkstar::sample {

inline constexpr std::size_t ping_bytes = 16;
inline constexpr std::size_t record_bytes = 24;

struct PingMessage {
    std::uint64_t sequence = 0;
    std::uint64_t sent = 0;

    bool operator==(const PingMessage&) const = default;
};

struct Record {
    std::uint64_t sequence = 0;
    std::uint64_t sent = 0;
    std::uint64_t arrived = 0;

    bool operator==(const Record&) const = default;
};

std::array<std::byte, ping_bytes> encode_ping(const PingMessage& ping);
std::optional<PingMessage> decode_ping(std::span<const std::byte> bytes);

std::array<std::byte, record_bytes> encode_record(const Record& record);
std::optional<Record> decode_record(std::span<const std::byte> bytes);

} // namespace darkstar::sample
