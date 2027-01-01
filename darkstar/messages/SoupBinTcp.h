#pragma once

#include "darkstar/messages/Fields.h"
#include "darkstar/messages/Types.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace darkstar::messages::soup {

// The most a packet's length may say. It counts the type and the payload but not itself
inline constexpr std::size_t max_packet_length = 1'024;
inline constexpr std::size_t max_payload = max_packet_length - 1;

enum class SoupType : char {
    debug = '+',
    login_accepted = 'A',
    login_rejected = 'J',
    sequenced = 'S',
    server_heartbeat = 'H',
    end_of_session = 'Z',
    login_request = 'L',
    unsequenced = 'U',
    client_heartbeat = 'R',
    logout_request = 'O',
};

[[nodiscard]] constexpr bool is_defined(SoupType type) noexcept {
    switch (type) {
    case SoupType::debug:
    case SoupType::login_accepted:
    case SoupType::login_rejected:
    case SoupType::sequenced:
    case SoupType::server_heartbeat:
    case SoupType::end_of_session:
    case SoupType::login_request:
    case SoupType::unsequenced:
    case SoupType::client_heartbeat:
    case SoupType::logout_request:
        return true;
    }
    return false;
}

enum class LoginRejectReason : char { not_authorized = 'A', session_not_available = 'S' };

[[nodiscard]] constexpr bool is_defined(LoginRejectReason reason) noexcept {
    switch (reason) {
    case LoginRejectReason::not_authorized:
    case LoginRejectReason::session_not_available:
        return true;
    }
    return false;
}

using Username = std::array<char, 6>;
using Password = std::array<char, 10>;

// What every packet starts with
namespace layout::header {
inline constexpr BigEndian<std::uint16_t, 0> length;
inline constexpr Code<SoupType, 2> type;
inline constexpr std::size_t bytes = 3;
static_assert(tiling_error(bytes, length, type) == 0);
}  // namespace layout::header

inline constexpr std::size_t header_bytes = layout::header::bytes;

// The login payloads, whose offsets count from the end of the header. Sequence numbers are text
namespace layout::login_request {
inline constexpr Alpha<6, 0> username;
inline constexpr Alpha<10, 6> password;
inline constexpr Alpha<10, 16> session;
inline constexpr Alpha<20, 26> next_sequence;
inline constexpr std::size_t bytes = 46;
static_assert(tiling_error(bytes, username, password, session, next_sequence) == 0);
}  // namespace layout::login_request

namespace layout::login_accepted {
inline constexpr Alpha<10, 0> session;
inline constexpr Alpha<20, 10> next_sequence;
inline constexpr std::size_t bytes = 30;
static_assert(tiling_error(bytes, session, next_sequence) == 0);
}  // namespace layout::login_accepted

namespace layout::login_rejected {
inline constexpr Code<LoginRejectReason, 0> reason;
inline constexpr std::size_t bytes = 1;
static_assert(tiling_error(bytes, reason) == 0);
}  // namespace layout::login_rejected

// Any packet. The payload belongs to whoever holds the bytes
struct SoupPacket {
    SoupType type{};
    std::span<const std::byte> payload;
};

// True for a defined type whose payload has the size that type needs. Inline, it costs nothing once
// a caller has looked at the type
[[nodiscard]] constexpr bool well_formed(const SoupPacket& packet) noexcept {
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

// Copies the payload in and returns the bytes written, or 0 having written nothing when out is too
// small. The packet must be well formed
[[nodiscard]] std::size_t encode(const SoupPacket& packet, std::span<std::byte> out) noexcept;

// Writes a packet's header and returns where its payload goes, to encode a message in place
template <std::size_t Bytes>
    requires(Bytes >= header_bytes && Bytes <= header_bytes + max_payload)
[[nodiscard]] std::span<std::byte, Bytes - header_bytes> start_packet(
    SoupType type, std::span<std::byte, Bytes> out) noexcept {
    namespace l = layout::header;
    write(out, l::length, static_cast<std::uint16_t>(Bytes - l::length.size));
    write(out, l::type, type);
    return out.template subspan<header_bytes>();
}

// packet_bytes counts the header too, unlike bytes in the other protocols
struct LoginRequest {
    static constexpr SoupType type = SoupType::login_request;
    static constexpr std::size_t packet_bytes = header_bytes + layout::login_request::bytes;
    std::uint64_t next_sequence{};
    Username username{};
    Password password{};
    SessionName session{};
    bool operator==(const LoginRequest&) const = default;
};

struct LoginAccepted {
    static constexpr SoupType type = SoupType::login_accepted;
    static constexpr std::size_t packet_bytes = header_bytes + layout::login_accepted::bytes;
    std::uint64_t next_sequence{};
    SessionName session{};
    bool operator==(const LoginAccepted&) const = default;
};

struct LoginRejected {
    static constexpr SoupType type = SoupType::login_rejected;
    static constexpr std::size_t packet_bytes = header_bytes + layout::login_rejected::bytes;
    LoginRejectReason reason{};
    bool operator==(const LoginRejected&) const = default;
};

// Nothing for another type, a wrong size, or a sequence number that is not spaces then digits
[[nodiscard]] std::optional<LoginRequest> decode_login_request(const SoupPacket& packet) noexcept;
[[nodiscard]] std::optional<LoginAccepted> decode_login_accepted(const SoupPacket& packet) noexcept;
[[nodiscard]] std::optional<LoginRejected> decode_login_rejected(const SoupPacket& packet) noexcept;

void encode(const LoginRequest& value,
            std::span<std::byte, LoginRequest::packet_bytes> out) noexcept;
void encode(const LoginAccepted& value,
            std::span<std::byte, LoginAccepted::packet_bytes> out) noexcept;
void encode(const LoginRejected& value,
            std::span<std::byte, LoginRejected::packet_bytes> out) noexcept;

}  // namespace darkstar::messages::soup
