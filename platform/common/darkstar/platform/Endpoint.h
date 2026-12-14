#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace darkstar::platform {

struct Endpoint {
    std::uint32_t address;  // IPv4
    std::uint16_t port;
    friend constexpr bool operator==(const Endpoint&, const Endpoint&) noexcept = default;
};

struct Datagram {
    std::span<std::byte> buffer;  // storage given by the caller
    std::uint32_t size;           // bytes received
    std::int64_t kernel_time;     // the kernel's receive time. CLOCK_REALTIME ns
    Endpoint source;
};

// A handle's identity kept when the handle moves
struct WakeId {
    std::uint64_t value;
};

}  // namespace darkstar::platform
