#pragma once

#include "darkstar/platform/Endpoint.h"
#include "darkstar/platform/Error.h"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <span>

namespace darkstar::platform {

class UdpSocket {
public:
    UdpSocket(UdpSocket&& other) noexcept;
    UdpSocket& operator=(UdpSocket&& other) noexcept;
    UdpSocket(const UdpSocket&) = delete;
    UdpSocket& operator=(const UdpSocket&) = delete;
    ~UdpSocket();

    [[nodiscard]] WakeId wake_id() const noexcept;
    [[nodiscard]] Endpoint local() const noexcept;           // bound address, port 0 resolved
    [[nodiscard]] std::uint64_t truncated() const noexcept;  // dropped as too big for their slot
    // Datagrams the kernel dropped before they were read, usually from a full receive buffer.
    // Costs a system call, so use it for monitoring, not every step.
    [[nodiscard]] std::expected<std::uint64_t, Error> dropped() const noexcept;
    // Fills up to 32 slots and returns how many. 0 when nothing is waiting.
    [[nodiscard]] std::expected<std::size_t, Error> receive_batch(std::span<Datagram> slots) noexcept;
    // false, with nothing sent, when the kernel's send queue is full.
    [[nodiscard]] std::expected<bool, Error> send(Endpoint to, std::span<const std::byte> bytes) noexcept;
    // After this, the send without an address goes to peer, and only peer's datagrams arrive.
    [[nodiscard]] std::expected<void, Error> connect(Endpoint peer) noexcept;
    // Sends to the connected peer, skipping the route lookup sendto does on every call.
    [[nodiscard]] std::expected<bool, Error> send(std::span<const std::byte> bytes) noexcept;

    struct Batch;  // the receive call's message headers, built once

private:
    friend class Machine;
    UdpSocket(int fd, Endpoint local);

    int fd_ = -1;
    Endpoint local_{};
    std::uint64_t truncated_ = 0;
    // Behind a pointer since the headers point into it and the socket can move.
    std::unique_ptr<Batch> batch_;
};

}  // namespace darkstar::platform
