#include "darkstar/sample/Messages.h"

namespace darkstar::sample {
namespace {

// Fixed size spans: an offset past the end fails to compile instead of writing past the array.
void put_u64(std::span<std::byte, 8> out, std::uint64_t value) {
    for (std::size_t i = 0; i < out.size(); ++i) {
        out[i] = static_cast<std::byte>(value >> (8 * i));  // the cast keeps the lowest 8 bits
    }
}

std::uint64_t get_u64(std::span<const std::byte, 8> in) {
    std::uint64_t value = 0;
    for (std::size_t i = 0; i < in.size(); ++i) {
        value |= std::to_integer<std::uint64_t>(in[i]) << (8 * i);
    }
    return value;
}

} // namespace

std::array<std::byte, ping_bytes> encode_ping(const PingMessage& ping) {
    std::array<std::byte, ping_bytes> bytes{};
    const std::span out{bytes};
    put_u64(out.subspan<0, 8>(), ping.sequence);
    put_u64(out.subspan<8, 8>(), ping.sent);
    return bytes;
}

std::optional<PingMessage> decode_ping(std::span<const std::byte> bytes) {
    if (bytes.size() != ping_bytes) {
        return std::nullopt;
    }
    const auto in = bytes.first<ping_bytes>();
    return PingMessage{.sequence = get_u64(in.subspan<0, 8>()), .sent = get_u64(in.subspan<8, 8>())};
}

std::array<std::byte, record_bytes> encode_record(const Record& record) {
    std::array<std::byte, record_bytes> bytes{};
    const std::span out{bytes};
    put_u64(out.subspan<0, 8>(), record.sequence);
    put_u64(out.subspan<8, 8>(), record.sent);
    put_u64(out.subspan<16, 8>(), record.arrived);
    return bytes;
}

std::optional<Record> decode_record(std::span<const std::byte> bytes) {
    if (bytes.size() != record_bytes) {
        return std::nullopt;
    }
    const auto in = bytes.first<record_bytes>();
    return Record{.sequence = get_u64(in.subspan<0, 8>()),
                  .sent = get_u64(in.subspan<8, 8>()),
                  .arrived = get_u64(in.subspan<16, 8>())};
}

} // namespace darkstar::sample
