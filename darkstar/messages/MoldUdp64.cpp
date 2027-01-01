#include "darkstar/messages/MoldUdp64.h"

#include "darkstar/platform/Assert.h"

namespace darkstar::messages::mold {

namespace l = layout::header;

std::optional<DownstreamPacket> DownstreamPacket::read(std::span<const std::byte> packet) noexcept {
    if (packet.size() < l::bytes) {
        return std::nullopt;
    }
    const DownstreamHeader header{
        .sequence = messages::read(packet, l::sequence),
        .count = messages::read(packet, l::count),
        .session = messages::read(packet, l::session),
    };
    const std::span<const std::byte> blocks = packet.subspan(l::bytes);
    const bool empty_kind = header.count == heartbeat || header.count == end_of_session;
    if (empty_kind && !blocks.empty()) {
        return std::nullopt;
    }
    return DownstreamPacket(header, blocks);
}

std::optional<RequestPacket> decode_request(std::span<const std::byte> packet) noexcept {
    if (packet.size() != l::bytes) {
        return std::nullopt;
    }
    return RequestPacket{
        .sequence = read(packet, l::sequence),
        .count = read(packet, l::count),
        .session = read(packet, l::session),
    };
}

void encode(const RequestPacket& value, std::span<std::byte, header_bytes> out) noexcept {
    write(out, l::session, value.session);
    write(out, l::sequence, value.sequence);
    write(out, l::count, value.count);
}

void encode(const DownstreamHeader& value, std::span<std::byte, header_bytes> out) noexcept {
    write(out, l::session, value.session);
    write(out, l::sequence, value.sequence);
    write(out, l::count, value.count);
}

Packer::Packer(std::span<std::byte> buffer, const SessionName& session,
               std::uint64_t first_sequence) noexcept
    : buffer_(buffer), first_(first_sequence) {
    DARKSTAR_ASSERT(buffer.size() >= l::bytes + block_length.size);
    write(buffer_, l::session, session);
    write(buffer_, l::sequence, first_sequence);
}

bool Packer::add(std::span<const std::byte> message) noexcept {
    DARKSTAR_ASSERT(message.size() <= buffer_.size() - l::bytes - block_length.size);
    DARKSTAR_ASSERT(message.size() <= longest_message);
    const std::size_t block = block_length.size + message.size();
    if (block > buffer_.size() - used_ || count_ == end_of_session - 1) {
        return false;
    }
    const std::span<std::byte> at = buffer_.subspan(used_, block);
    write(at, block_length, static_cast<std::uint16_t>(message.size()));
    copy_bytes(at.subspan(block_length.size), message);
    used_ += block;
    ++count_;
    return true;
}

std::span<const std::byte> Packer::finish() noexcept {
    write(buffer_, l::count, count_);
    return buffer_.first(used_);
}

void Packer::restart() noexcept {
    first_ += count_;
    count_ = 0;
    used_ = header_bytes;
    write(buffer_, l::sequence, first_);
}

}  // namespace darkstar::messages::mold
