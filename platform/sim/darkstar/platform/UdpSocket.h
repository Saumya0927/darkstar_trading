#pragma once

#include "darkstar/platform/Endpoint.h"
#include "darkstar/platform/Error.h"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>

namespace darkstar::platform {

namespace detail {
class WorldState;
}

class UdpSocket {
public:
    UdpSocket(UdpSocket&& other) noexcept;
    UdpSocket& operator=(UdpSocket&& other) noexcept;
    UdpSocket(const UdpSocket&) = delete;
    UdpSocket& operator=(const UdpSocket&) = delete;
    ~UdpSocket();

    [[nodiscard]] WakeId wake_id() const noexcept;
    [[nodiscard]] Endpoint local() const noexcept;
    [[nodiscard]] std::uint64_t dropped_too_big() const noexcept;
    // Datagrams dropped because the receive buffer was full.
    [[nodiscard]] std::expected<std::uint64_t, Error> dropped() const noexcept;
    [[nodiscard]] std::expected<std::size_t, Error> receive_batch(std::span<Datagram> slots) noexcept;
    [[nodiscard]] std::expected<bool, Error> send(Endpoint to, std::span<const std::byte> bytes) noexcept;
    // From then on, send(bytes) goes to peer and only peer's datagrams arrive.
    [[nodiscard]] std::expected<void, Error> connect(Endpoint peer) noexcept;
    // Sends to the connected peer, skipping the route lookup. Fails as invalid with no peer.
    [[nodiscard]] std::expected<bool, Error> send(std::span<const std::byte> bytes) noexcept;

private:
    friend class Machine;
    friend class detail::WorldState;
    UdpSocket(detail::WorldState& world, std::uint64_t id) noexcept : world_(&world), id_(id) {}

    detail::WorldState* world_ = nullptr;
    std::uint64_t id_ = 0;  // 0: moved from
};

}  // namespace darkstar::platform
