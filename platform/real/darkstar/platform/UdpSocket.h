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
    [[nodiscard]] Endpoint local() const noexcept;           // the bound address, for port 0
    [[nodiscard]] std::uint64_t truncated() const noexcept;  // dropped because they did not fit
    // Datagrams the kernel discarded before this socket read them, mostly for a full receive
    // buffer; a system call, for monitoring, not for every step.
    [[nodiscard]] std::expected<std::uint64_t, Error> dropped() const noexcept;
    // At most 32 a call; 0 when nothing is waiting.
    [[nodiscard]] std::expected<std::size_t, Error> receive_batch(std::span<Datagram> slots) noexcept;
    // false: the kernel's queue is full.
    [[nodiscard]] std::expected<bool, Error> send(Endpoint to, std::span<const std::byte> bytes) noexcept;
    // Fixes the peer: the address-free send goes to it, and only its datagrams arrive from then on.
    [[nodiscard]] std::expected<void, Error> connect(Endpoint peer) noexcept;
    // To the peer; skips the per-send route lookup.
    [[nodiscard]] std::expected<bool, Error> send(std::span<const std::byte> bytes) noexcept;

    struct Batch;  // the receive call's message headers, built once

private:
    friend class Machine;
    UdpSocket(int fd, Endpoint local);

    int fd_ = -1;
    Endpoint local_{};
    std::uint64_t truncated_ = 0;
    // Behind a pointer: the headers point into the block itself, and the socket moves.
    std::unique_ptr<Batch> batch_;
};

}  // namespace darkstar::platform
