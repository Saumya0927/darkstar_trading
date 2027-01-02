#include "darkstar/venue/Outbox.h"

#include "darkstar/platform/Assert.h"

#include <algorithm>
#include <cstdint>

namespace darkstar::venue {

Outbox::Outbox(const Routes& routes, std::span<PublishedRing* const> rings) : routes_(routes) {
    // Checked once here, in release too, so that sending need not check every message
    const auto has_ring = [&](std::uint8_t channel) {
        return channel < every_channel && routes.publisher[channel] < rings.size();
    };
    if (!std::ranges::all_of(routes.channel, has_ring)) {
        platform::assertion_failed("every stock's channel has a publisher with a ring", __FILE__,
                                   __LINE__);
    }
    ways_.reserve(rings.size());
    for (PublishedRing* ring : rings) {
        ways_.push_back(Way{.ring = ring, .waiting = {}, .moved = 0});
    }
}

void Outbox::send(PublishedSlot& slot, dhft::StockId stock) {
    if (stock == 0) {
        slot.channel = every_channel;
        for (Way& way : ways_) {
            give(way, slot);
        }
        return;
    }
    slot.channel = routes_.channel[stock];
    give(ways_[routes_.publisher[slot.channel]], slot);
}

void Outbox::give(Way& way, const PublishedSlot& slot) {
    // While older messages wait a new one must not pass them, even if the ring has room again
    if (!way.waiting.empty() || !way.ring->push(slot)) {
        way.waiting.push_back(slot);
        ++waiting_;
    }
}

bool Outbox::empty_into_rings() noexcept {
    if (waiting_ == 0) {
        return true;
    }
    for (Way& way : ways_) {
        while (way.moved < way.waiting.size() && way.ring->push(way.waiting[way.moved])) {
            ++way.moved;
            --waiting_;
        }
        if (way.moved == way.waiting.size()) {
            way.waiting.clear();
            way.moved = 0;
        }
    }
    return waiting_ == 0;
}

}  // namespace darkstar::venue
