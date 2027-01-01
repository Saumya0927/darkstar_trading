#include "darkstar/messages/SoupBinTcp.h"

#include "darkstar/platform/Assert.h"

#include <algorithm>
#include <charconv>
#include <cstring>

namespace darkstar::messages::soup {

namespace {

// Wide enough for any 64 bit number
using SequenceText = std::array<char, 20>;

SequenceText to_text(std::uint64_t value) noexcept {
    SequenceText text;
    text.fill(' ');
    std::size_t at = text.size();
    do {
        text[--at] = static_cast<char>('0' + value % 10);
        value /= 10;
    } while (value != 0);
    return text;
}

// from_chars takes no sign for an unsigned number and reports one too large
std::optional<std::uint64_t> to_number(const SequenceText& text) noexcept {
    const char* const end = text.data() + text.size();
    const char* const digits = std::find_if(text.data(), end, [](char c) { return c != ' '; });
    std::uint64_t value = 0;
    const auto [stopped, error] = std::from_chars(digits, end, value);
    if (error != std::errc{} || stopped != end) {
        return std::nullopt;
    }
    return value;
}

void write_header(std::span<std::byte> out, SoupType type, std::size_t payload) noexcept {
    namespace l = layout::header;
    write(out, l::length, static_cast<std::uint16_t>(l::type.size + payload));
    write(out, l::type, type);
}

}  // namespace

bool well_formed(const SoupPacket& packet) noexcept {
    const std::size_t size = packet.payload.size();
    switch (packet.type) {
    case SoupType::debug:
    case SoupType::sequenced:
    case SoupType::unsequenced:
        return size <= max_payload;
    case SoupType::login_request:
        return size == layout::login_request::bytes;
    case SoupType::login_accepted:
        return size == layout::login_accepted::bytes;
    case SoupType::login_rejected:
        return size == layout::login_rejected::bytes;
    case SoupType::server_heartbeat:
    case SoupType::client_heartbeat:
    case SoupType::end_of_session:
    case SoupType::logout_request:
        return size == 0;
    }
    return false;
}

std::size_t encode(const SoupPacket& packet, std::span<std::byte> out) noexcept {
    DARKSTAR_ASSERT(well_formed(packet));
    const std::size_t bytes = header_bytes + packet.payload.size();
    DARKSTAR_ASSERT(bytes <= out.size());
    write_header(out, packet.type, packet.payload.size());
    if (!packet.payload.empty()) {
        std::memcpy(out.data() + header_bytes, packet.payload.data(), packet.payload.size());
    }
    return bytes;
}

std::optional<LoginRequest> decode_login_request(const SoupPacket& packet) noexcept {
    namespace l = layout::login_request;
    if (packet.type != LoginRequest::type || packet.payload.size() != l::bytes) {
        return std::nullopt;
    }
    const std::optional<std::uint64_t> next = to_number(read(packet.payload, l::next_sequence));
    if (!next) {
        return std::nullopt;
    }
    return LoginRequest{
        .next_sequence = *next,
        .username = read(packet.payload, l::username),
        .password = read(packet.payload, l::password),
        .session = read(packet.payload, l::session),
    };
}

std::optional<LoginAccepted> decode_login_accepted(const SoupPacket& packet) noexcept {
    namespace l = layout::login_accepted;
    if (packet.type != LoginAccepted::type || packet.payload.size() != l::bytes) {
        return std::nullopt;
    }
    const std::optional<std::uint64_t> next = to_number(read(packet.payload, l::next_sequence));
    if (!next) {
        return std::nullopt;
    }
    return LoginAccepted{
        .next_sequence = *next,
        .session = read(packet.payload, l::session),
    };
}

std::optional<LoginRejected> decode_login_rejected(const SoupPacket& packet) noexcept {
    namespace l = layout::login_rejected;
    if (packet.type != LoginRejected::type || packet.payload.size() != l::bytes) {
        return std::nullopt;
    }
    return LoginRejected{.reason = read(packet.payload, l::reason)};
}

void encode(const LoginRequest& value, std::span<std::byte, LoginRequest::bytes> out) noexcept {
    namespace l = layout::login_request;
    write_header(out, LoginRequest::type, l::bytes);
    const std::span<std::byte> payload = out.subspan<header_bytes>();
    write(payload, l::username, value.username);
    write(payload, l::password, value.password);
    write(payload, l::session, value.session);
    write(payload, l::next_sequence, to_text(value.next_sequence));
}

void encode(const LoginAccepted& value, std::span<std::byte, LoginAccepted::bytes> out) noexcept {
    namespace l = layout::login_accepted;
    write_header(out, LoginAccepted::type, l::bytes);
    const std::span<std::byte> payload = out.subspan<header_bytes>();
    write(payload, l::session, value.session);
    write(payload, l::next_sequence, to_text(value.next_sequence));
}

void encode(const LoginRejected& value, std::span<std::byte, LoginRejected::bytes> out) noexcept {
    namespace l = layout::login_rejected;
    write_header(out, LoginRejected::type, l::bytes);
    write(out.subspan<header_bytes>(), l::reason, value.reason);
}

}  // namespace darkstar::messages::soup
