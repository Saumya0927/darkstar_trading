#include "darkstar/sample/Messages.h"
#include <array>
#include <cstdint>


namespace darkstar::sample {
namespace {

void put_u64(std::span<std::byte> out, std::size_t at, std::uint64_t value) {
    for (std::size_t i = 0; i < 8; ++i) {
        out[at + i] = static_cast<std::byte>((value >> (8 * i)) & 0xFF);
    }
}

std::uint64_t get_u64(std::span<const std::byte> in, std::size_t at) {
    std::uint64_t value = 0;
    for (std::size_t i = 0; i < 8; ++i) {
        value |= std::to_integer<std::uint64_t>(in[at + i]) << (8 * i);
    }
    return value;
}

} //namespace

std::array<std::byte, 16> encode_ping(const Ping& ping){
    std::array<std::byte, 16> bytes{ };
    put_u64(bytes, 0, ping.sequence);
    put_u64(bytes, 8, ping.sent);
    return bytes;
}

std::optional<Ping> decode_ping(std::span<const std::byte> bytes) {
    if (bytes.size() != 16) {
        return std::nullopt;
    }
    return Ping{get_u64(bytes, 0), get_u64(bytes, 8)};
}

std::array<std::byte, 24> encode_record(const Record& record) {
    std::array<std::byte, 24> bytes{ };
    put_u64(bytes, 0, record.sequence);
    put_u64(bytes, 8, record.sent);
    put_u64(bytes, 16, record.arrived);
    return bytes;
}

std::optional<Record> decode_record(std::span<const std::byte> bytes) {
    if (bytes.size() != 24) {
        return std::nullopt;
    }
    return Record{get_u64(bytes, 0), get_u64(bytes, 8), get_u64(bytes, 16)};
}

} //namespace darkstar::sample
