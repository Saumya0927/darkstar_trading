#pragma once

#include "darkstar/messages/Types.h"

#include <cstdint>
#include <optional>

namespace darkstar::messages {

inline constexpr std::uint32_t largest_epoch = 99'999'999;
inline constexpr std::uint8_t largest_thread = 99;

// One strategy thread's session with the venue. The epoch rises each time another machine takes
// over trading, which lets the venue refuse the machine that should have stopped
struct OrderSession {
    std::uint32_t epoch = 0;
    std::uint8_t thread = 0;
    bool operator==(const OrderSession&) const = default;
};

// Eight digits of epoch then two of thread: epoch 7 thread 1 is 0000000701
[[nodiscard]] SessionName session_name(OrderSession session) noexcept;

// Nothing when any character is not a digit
[[nodiscard]] std::optional<OrderSession> parse_session_name(const SessionName& name) noexcept;

// The session name padded to fill the field. Every order carries it to say which session sent it
[[nodiscard]] ClOrdId cl_ord_id(const SessionName& name) noexcept;

}  // namespace darkstar::messages
