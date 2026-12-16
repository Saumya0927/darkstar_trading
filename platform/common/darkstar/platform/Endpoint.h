#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace darkstar::platform {

// IPv4 address and port, both in host byte order.
struct Endpoint {
    std::uint32_t address;
    std::uint16_t port;
    friend constexpr bool operator==(const Endpoint&, const Endpoint&) noexcept = default;
};

struct Datagram {
    std::span<std::byte> buffer;  // storage given by the caller
    std::uint32_t size;           // bytes received
    std::int64_t kernel_time;     // kernel receive time, CLOCK_REALTIME ns
    Endpoint source;
};

// Names a handle for Runner::wake_on. Still valid after the handle is moved.
struct WakeId {
    std::uint64_t value;
};

}  // namespace darkstar::platform
