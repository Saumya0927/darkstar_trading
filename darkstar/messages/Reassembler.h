#pragma once

#include "darkstar/messages/SoupBinTcp.h"

#include <array>
#include <cstddef>
#include <optional>
#include <span>

namespace darkstar::messages::soup {

inline constexpr std::size_t reassembler_bytes = 2'048;

// Rebuilds whole packets from one connection's TCP reads, whatever their size. Call next until it
// returns nothing before asking for space again
class Reassembler {
public:
    Reassembler() = default;
    // The packets handed out point into this buffer
    Reassembler(const Reassembler&) = delete;
    Reassembler& operator=(const Reassembler&) = delete;

    // Where the next read writes. Packets returned earlier are no longer valid after this
    [[nodiscard]] std::span<std::byte> space() noexcept;

    // How many bytes that read wrote
    void received(std::size_t bytes) noexcept;

    // The next whole packet, or nothing when more bytes are needed or the stream is broken
    [[nodiscard]] std::optional<SoupPacket> next() noexcept;

    // Forgets everything received, for a new connection
    void reset() noexcept {
        first_ = 0;
        last_ = 0;
        failed_ = false;
    }

    // True until reset once a length is 0 or above max_packet_length
    [[nodiscard]] bool failed() const noexcept { return failed_; }

private:
    // Bytes from first_ up to last_ have arrived and are not yet part of a returned packet
    std::size_t first_ = 0;
    std::size_t last_ = 0;
    bool failed_ = false;
    std::array<std::byte, reassembler_bytes> buffer_{};
};

}  // namespace darkstar::messages::soup
