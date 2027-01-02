#pragma once

#include "darkstar/platform/Step.h"
#include "darkstar/venue/DayClock.h"
#include "darkstar/venue/Outbox.h"
#include "darkstar/venue/Slots.h"

#include <dhft/Market.h>

#include <bitset>
#include <cstddef>
#include <optional>

namespace darkstar::venue {

// One bit for each stock locate
using StockFlags = std::bitset<std::size_t{1} << 16>;

// The buyer or seller whose trades the day file reports one execution at a time
struct ArrivingOrder {
    // From the front of the day ring to its last execution
    std::size_t slots{};
    // What it can take from the orders it names
    dhft::Quantity size{};
    bool operator==(const ArrivingOrder&) const = default;
};

// The arriving order at the front of the day ring, which must be a printable execution. Nothing
// while the ring does not show where it ends
[[nodiscard]] std::optional<ArrivingOrder> arriving_order(DayRing& day,
                                                          const dhft::Market& market) noexcept;

// Plays the day's messages into the books and publishes what the books say happened
class Replayer {
public:
    Replayer(dhft::Market& market, DayClock& clock, Outbox& outbox) noexcept
        : market_(market), clock_(clock), outbox_(outbox) {}
    Replayer(const Replayer&) = delete;
    Replayer& operator=(const Replayer&) = delete;

    // Plays what is due until limit messages are played, which the last arriving order may pass,
    // and returns how many it played. Stops early while the outbox waits for room
    std::size_t play(DayRing& day, platform::Ticks now, std::size_t limit);

    // False before the stock's first trading state too
    [[nodiscard]] bool trading(dhft::StockId stock) const noexcept { return trading_[stock]; }

private:
    dhft::Market& market_;
    DayClock& clock_;
    Outbox& outbox_;
    StockFlags trading_;
};

}  // namespace darkstar::venue
