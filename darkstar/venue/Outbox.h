#pragma once

#include "darkstar/messages/Itch.h"
#include "darkstar/platform/Step.h"
#include "darkstar/venue/Slots.h"

#include <dhft/Market.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace darkstar::venue {

// Which channel carries each stock and which publisher sends each channel
struct Routes {
    std::array<std::uint8_t, std::size_t{1} << 16> channel{};
    std::array<std::uint8_t, every_channel> publisher{};
};

// What the deciding thread has published, on its way to the publishers' rings. What a full ring
// cannot take waits here in order, and the venue plays nothing new until it has gone
class Outbox {
public:
    // One ring for each publisher
    Outbox(const Routes& routes, std::span<PublishedRing* const> rings);
    Outbox(const Outbox&) = delete;
    Outbox& operator=(const Outbox&) = delete;

    template <class Message>
    void publish(const Message& message, platform::Ticks made) {
        PublishedSlot slot;
        encode(message, std::span(slot.message).template first<Message::bytes>());
        slot.length = Message::bytes;
        slot.made = made;
        send(slot, message.locate);
    }
    // The day's message as it is
    void publish(const DaySlot& message, platform::Ticks made) {
        PublishedSlot slot{.message = message.message, .length = message.length, .made = made};
        send(slot, message.locate());
    }

    // Whether anything waits for room in a ring
    [[nodiscard]] bool waiting() const noexcept { return waiting_ != 0; }
    // Moves what waits as far as the rings have room, and says whether all of it has gone
    [[nodiscard]] bool empty_into_rings() noexcept;

private:
    struct Way {
        PublishedRing* ring;
        std::vector<PublishedSlot> waiting;
        std::size_t moved;  // how many of waiting the ring has taken
    };

    void send(PublishedSlot& slot, dhft::StockId stock);
    void give(Way& way, const PublishedSlot& slot);

    Routes routes_;
    std::vector<Way> ways_;
    std::size_t waiting_ = 0;
};

}  // namespace darkstar::venue
