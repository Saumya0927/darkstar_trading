#pragma once

#include "darkstar/messages/Fields.h"
#include "darkstar/messages/Types.h"

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <type_traits>

namespace darkstar::messages::mold {

inline constexpr std::size_t header_bytes = 20;
inline constexpr std::uint16_t heartbeat = 0;
inline constexpr std::uint16_t end_of_session = 0xFFFF;

// The downstream header and the request packet share this layout
namespace layout::header {
inline constexpr Alpha<10, 0> session;
inline constexpr BigEndian<std::uint64_t, 10> sequence;
inline constexpr BigEndian<std::uint16_t, 18> count;
inline constexpr std::size_t bytes = header_bytes;
static_assert(tiling_error(bytes, session, sequence, count) == 0);
}  // namespace layout::header

// Each message block starts with its message's length
inline constexpr BigEndian<std::uint16_t, 0> block_length;
inline constexpr std::size_t longest_message = std::numeric_limits<std::uint16_t>::max();

struct DownstreamHeader {
    std::uint64_t sequence{};
    std::uint16_t count{};
    SessionName session{};
    bool operator==(const DownstreamHeader&) const = default;
};

struct RequestPacket {
    std::uint64_t sequence{};
    std::uint16_t count{};
    SessionName session{};
    bool operator==(const RequestPacket&) const = default;
};

// Where a walk over a packet's blocks stopped. When it is not whole, whatever the packet held from
// next_sequence on is missing. A late packet can end before what a receiver already has
struct Walk {
    std::uint64_t next_sequence = 0;
    bool whole = false;
    bool operator==(const Walk&) const = default;
};

// A packet whose header has been checked. Its blocks are checked as they are walked
class DownstreamPacket {
public:
    [[nodiscard]] static std::optional<DownstreamPacket> read(
        std::span<const std::byte> packet) noexcept;

    [[nodiscard]] const DownstreamHeader& header() const noexcept { return header_; }

    // Heartbeats and end of session carry no messages whatever their count says
    [[nodiscard]] std::uint16_t message_count() const noexcept {
        return header_.count == end_of_session ? 0 : header_.count;
    }

    // One past the last message, or the next one to expect when the packet carries none
    [[nodiscard]] std::uint64_t end_sequence() const noexcept {
        return header_.sequence + message_count();
    }

    // Hands on each message that lies inside the packet and stops at the first that does not
    template <class F>
        requires std::invocable<F&, std::uint64_t, std::span<const std::byte>>
    [[nodiscard]] Walk for_each_message(F&& f) const
        noexcept(std::is_nothrow_invocable_v<F&, std::uint64_t, std::span<const std::byte>>) {
        std::span<const std::byte> rest = blocks_;
        std::uint64_t sequence = header_.sequence;
        const std::uint16_t count = message_count();
        for (std::uint16_t i = 0; i < count; ++i) {
            if (rest.size() < block_length.size) {
                return {.next_sequence = sequence, .whole = false};
            }
            const std::size_t length = messages::read(rest, block_length);
            rest = rest.subspan(block_length.size);
            if (rest.size() < length) {
                return {.next_sequence = sequence, .whole = false};
            }
            f(sequence, rest.first(length));
            rest = rest.subspan(length);
            ++sequence;
        }
        return {.next_sequence = sequence, .whole = rest.empty()};
    }

private:
    DownstreamPacket(const DownstreamHeader& header, std::span<const std::byte> blocks) noexcept
        : header_(header), blocks_(blocks) {}

    DownstreamHeader header_;
    std::span<const std::byte> blocks_;
};

[[nodiscard]] std::optional<RequestPacket> decode_request(
    std::span<const std::byte> packet) noexcept;
void encode(const RequestPacket& value, std::span<std::byte, header_bytes> out) noexcept;
// For a heartbeat or an end of session, which are a header alone
void encode(const DownstreamHeader& value, std::span<std::byte, header_bytes> out) noexcept;

// Fills the caller's buffer with blocks, the buffer's size being the packet limit
class Packer {
public:
    Packer(std::span<std::byte> buffer, const SessionName& session,
           std::uint64_t first_sequence) noexcept;
    // Two packers on one buffer would overwrite each other
    Packer(const Packer&) = delete;
    Packer& operator=(const Packer&) = delete;

    // Writes nothing and returns false when the block does not fit or the count is full
    [[nodiscard]] bool add(std::span<const std::byte> message) noexcept;

    // Writes the count and returns the packet to send. Restart before adding to the next one
    [[nodiscard]] std::span<const std::byte> finish() noexcept;

    // Starts the next packet over the one finish returned, numbered from where it ended
    void restart() noexcept;

    [[nodiscard]] std::uint64_t next_sequence() const noexcept { return first_ + count_; }

private:
    std::span<std::byte> buffer_;
    std::uint64_t first_;
    std::size_t used_ = header_bytes;
    std::uint16_t count_ = 0;
};

}  // namespace darkstar::messages::mold
