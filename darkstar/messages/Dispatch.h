#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <type_traits>
#include <utility>

namespace darkstar::messages {

// What a dispatch did with a message, for the caller to count as it needs
enum class Dispatch : std::uint8_t { handled, unhandled, unknown_type, bad_size };

template <class Handler, class Message>
concept Handles = requires(Handler& handler, const Message& message) { handler.on(message); };

// An on that cannot take a const message, which dispatch would otherwise skip without a word
template <class Handler, class Message>
concept HandlesWrongly =
    !Handles<Handler, Message> &&
    (requires(std::remove_const_t<Handler>& handler, Message& message) { handler.on(message); } ||
     requires(std::remove_const_t<Handler>& handler, Message&& message) {
         handler.on(std::move(message));
     });

namespace detail {
// The message type comes from the decoder, so a case cannot pair one type with another's decoder
template <auto decode, class Handler>
Dispatch deliver(std::span<const std::byte> message, Handler& handler) {
    using Message = typename decltype(decode(message))::value_type;
    if constexpr (Handles<Handler, Message>) {
        const std::optional<Message> decoded = decode(message);
        if (!decoded) {
            return Dispatch::bad_size;
        }
        static_cast<void>(handler.on(*decoded));
        return Dispatch::handled;
    } else {
        static_assert(!HandlesWrongly<Handler, Message>,
                      "on must take its message by const reference or by value");
        return Dispatch::unhandled;
    }
}
}  // namespace detail

}  // namespace darkstar::messages
