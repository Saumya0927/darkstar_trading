#include "darkstar/messages/OrderSession.h"

#include "darkstar/platform/Assert.h"

#include <algorithm>
#include <cstddef>

namespace darkstar::messages {

SessionName session_name(OrderSession session) noexcept {
    DARKSTAR_ASSERT(session.epoch <= largest_epoch && session.thread <= largest_thread);
    std::uint64_t number = std::uint64_t{session.epoch} * 100 + session.thread;
    SessionName name;
    for (std::size_t i = name.size(); i > 0; --i) {
        name[i - 1] = static_cast<char>('0' + number % 10);
        number /= 10;
    }
    return name;
}

std::optional<OrderSession> parse_session_name(const SessionName& name) noexcept {
    std::uint64_t number = 0;
    for (const char c : name) {
        if (c < '0' || c > '9') {
            return std::nullopt;
        }
        number = number * 10 + static_cast<std::uint64_t>(c - '0');
    }
    return OrderSession{
        .epoch = static_cast<std::uint32_t>(number / 100),
        .thread = static_cast<std::uint8_t>(number % 100),
    };
}

ClOrdId cl_ord_id(const SessionName& name) noexcept {
    ClOrdId id;
    id.fill(' ');
    std::ranges::copy(name, id.begin());
    return id;
}

}  // namespace darkstar::messages
