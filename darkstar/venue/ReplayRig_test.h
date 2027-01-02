#pragma once

#include "darkstar/messages/Itch.h"
#include "darkstar/messages/Types.h"
#include "darkstar/platform/Step.h"
#include "darkstar/venue/DayClock.h"
#include "darkstar/venue/Outbox.h"
#include "darkstar/venue/Replayer.h"
#include "darkstar/venue/Slots.h"

#include <dhft/Market.h>

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace darkstar::venue {

template <class Message>
std::vector<std::byte> bytes_of(const Message& message) {
    std::vector<std::byte> out(Message::bytes);
    encode(message, std::span<std::byte, Message::bytes>(out));
    return out;
}

// The type's letter and then every byte, so a failing test shows which byte is wrong
inline std::string text_of(std::span<const std::byte> message) {
    constexpr std::string_view digits = "0123456789ABCDEF";
    std::string out;
    for (const std::byte byte : message) {
        const auto value = std::to_integer<unsigned>(byte);
        if (out.empty()) {
            out.push_back(static_cast<char>(value));
        }
        out.push_back(' ');
        out.push_back(digits[value >> 4]);
        out.push_back(digits[value & 0xF]);
    }
    return out;
}

// The texts of messages given as structs
template <class... Message>
std::vector<std::string> texts(const Message&... messages) {
    return {text_of(bytes_of(messages))...};
}

// Aligned memory for one Market
class BookMemory {
public:
    explicit BookMemory(dhft::MarketLimits limits)
        : lines_(dhft::Market::bytes_needed(limits) / sizeof(Line) + 1) {}
    [[nodiscard]] std::span<std::byte> bytes() noexcept {
        return std::as_writable_bytes(std::span(lines_));
    }

private:
    struct alignas(dhft::Market::kAlignment) Line {
        std::array<std::byte, dhft::Market::kAlignment> bytes;
    };
    std::vector<Line> lines_;
};

// A replayer with its books, rings and clock. Every message is due unless a test sets its own clock
class ReplayRig {
public:
    struct Room {
        std::size_t day = 1'024;
        std::size_t published = 4'096;
    };
    static constexpr dhft::MarketLimits limits{.orders = 8'192, .levels = 4'096};

    ReplayRig() : ReplayRig(DayClock(Pace::full, {}, 1'000'000'000), Room{}) {
        clock.begin_window(0);
    }
    explicit ReplayRig(Room room) : ReplayRig(DayClock(Pace::full, {}, 1'000'000'000), room) {
        clock.begin_window(0);
    }
    explicit ReplayRig(DayClock day_clock) : ReplayRig(day_clock, Room{}) {}

    template <class... Message>
    void give(const Message&... messages) {
        (push(day_slot(bytes_of(messages))), ...);
    }
    void push(const DaySlot& slot) { ASSERT_TRUE(day.push(slot)) << "the day ring is full"; }
    void end_day() { push(DaySlot{}); }

    std::size_t play(platform::Ticks now = 0, std::size_t limit = 1'000'000) {
        return replayer.play(day, now, limit);
    }

    // Takes everything out of the published ring
    std::vector<std::string> published() {
        std::vector<std::string> out;
        while (const PublishedSlot* slot = ring.front()) {
            out.push_back(text_of(slot->bytes()));
            ring.pop();
        }
        return out;
    }

private:
    ReplayRig(DayClock day_clock, Room room)
        : memory_(limits),
          day_slots_(room.day),
          published_slots_(room.published),
          clock(day_clock) {}

    BookMemory memory_;
    std::vector<DaySlot> day_slots_;
    std::vector<PublishedSlot> published_slots_;

public:
    dhft::Market market{limits, memory_.bytes()};
    DayRing day{day_slots_};
    PublishedRing ring{published_slots_};
    DayClock clock;
    std::array<PublishedRing*, 1> rings{&ring};
    Outbox outbox{Routes{}, rings};
    Replayer replayer{market, clock, outbox};
};

}  // namespace darkstar::venue
