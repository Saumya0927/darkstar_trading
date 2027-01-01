#include "darkstar/messages/Reassembler.h"

#include "darkstar/platform/Assert.h"

#include <cstring>
#include <optional>

namespace darkstar::messages::soup {

std::span<std::byte> Reassembler::space() noexcept {
    const std::size_t unread = last_ - first_;
    if (unread != 0) {
        std::memmove(buffer_.data(), buffer_.data() + first_, unread);
    }
    first_ = 0;
    last_ = unread;
    DARKSTAR_ASSERT(last_ < buffer_.size());
    return std::span(buffer_).subspan(last_);
}

void Reassembler::received(std::size_t bytes) noexcept {
    DARKSTAR_ASSERT(bytes <= buffer_.size() - last_);
    last_ += bytes;
}

std::optional<SoupPacket> Reassembler::next() noexcept {
    const auto unread = std::span<const std::byte>(buffer_).subspan(first_, last_ - first_);
    if (unread.size() < layout::header::length.size) {
        return std::nullopt;
    }
    const std::size_t length = read(unread, layout::header::length);
    if (length == 0 || length > max_packet_length) {
        // The bad length stays in front so every later call stops on it too
        failed_ = true;
        return std::nullopt;
    }
    const std::size_t whole = layout::header::length.size + length;
    if (unread.size() < whole) {
        return std::nullopt;
    }
    first_ += whole;
    return SoupPacket{
        .type = read(unread, layout::header::type),
        .payload = unread.subspan(header_bytes, whole - header_bytes),
    };
}

}  // namespace darkstar::messages::soup
