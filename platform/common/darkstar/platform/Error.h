#pragma once

#include <cstdint>
#include <string_view>

namespace darkstar::platform {

// 8 bytes so std::expected results of seam calls come back in registers
struct Error {
    enum class Kind : std::uint8_t {
        closed,
        refused,
        unreachable,
        address_in_use,
        not_found,
        permission,
        disk_full,
        io,
        invalid,
    };
    enum class Operation : std::uint8_t { bind, receive, send, open, append, flush, read, free_space, connect };

    Kind kind;
    Operation operation;
    int system;  // errno for real and 0 in simulation
};

constexpr std::string_view operation_name(Error::Operation operation) noexcept {
    switch (operation) {
    case Error::Operation::bind:
        return "bind";
    case Error::Operation::receive:
        return "receive";
    case Error::Operation::send:
        return "send";
    case Error::Operation::open:
        return "open";
    case Error::Operation::append:
        return "append";
    case Error::Operation::flush:
        return "flush";
    case Error::Operation::read:
        return "read";
    case Error::Operation::free_space:
        return "free_space";
    case Error::Operation::connect:
        return "connect";
    }
    return "unknown";
}

}  // namespace darkstar::platform
