#pragma once

#include "darkstar/core/Ring.h"
#include "darkstar/messages/Fields.h"
#include "darkstar/messages/Itch.h"
#include "darkstar/messages/Types.h"
#include "darkstar/platform/Assert.h"
#include "darkstar/platform/Step.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace darkstar::venue {

namespace itch = messages::itch;

// ITCH's longest type is the order imbalance indicator
inline constexpr std::size_t longest_message = itch::NetOrderImbalance::bytes;

// One message of the day file. Length 0 says the file has ended
struct alignas(64) DaySlot {
    std::array<std::byte, longest_message> message{};
    std::uint16_t length = 0;

    [[nodiscard]] std::span<const std::byte> bytes() const noexcept {
        return std::span(message).first(length);
    }
    // Every type starts with its type, stock and time, so these need no decoding
    [[nodiscard]] itch::ItchType type() const noexcept {
        return read(std::span(message), itch::layout::order_delete::type);
    }
    [[nodiscard]] std::uint16_t locate() const noexcept {
        return read(std::span(message), itch::layout::order_delete::locate);
    }
    [[nodiscard]] messages::DayNanos time() const noexcept {
        return read(std::span(message), itch::layout::order_delete::time);
    }
};
static_assert(sizeof(DaySlot) == 64);

// Checked in release too, since the bytes come from a file
[[nodiscard]] inline DaySlot day_slot(std::span<const std::byte> message) noexcept {
    if (message.empty() || message.size() > longest_message) {
        platform::assertion_failed("a day message has 1 to 50 bytes", __FILE__, __LINE__);
    }
    DaySlot slot;
    messages::copy_bytes(slot.message, message);
    slot.length = static_cast<std::uint16_t>(message.size());
    return slot;
}

// Messages of no stock, such as the start of market hours, go out on every channel
inline constexpr std::uint8_t every_channel = 0xFF;

// One ITCH message on its way to a publisher
struct alignas(64) PublishedSlot {
    std::array<std::byte, longest_message> message{};
    std::uint16_t length = 0;
    std::uint8_t channel = 0;
    platform::Ticks made = 0;

    [[nodiscard]] std::span<const std::byte> bytes() const noexcept {
        return std::span(message).first(length);
    }
};
static_assert(sizeof(PublishedSlot) == 64);

using DayRing = core::Ring<DaySlot>;
using PublishedRing = core::Ring<PublishedSlot>;

}  // namespace darkstar::venue
