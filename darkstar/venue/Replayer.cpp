#include "darkstar/venue/Replayer.h"

#include "darkstar/messages/Dispatch.h"
#include "darkstar/messages/Fields.h"
#include "darkstar/platform/Assert.h"

#include <algorithm>
#include <cstdint>
#include <span>

namespace darkstar::venue {

namespace {

using dhft::OrderId;
using dhft::Quantity;

// Both kinds of execution name their order and shares in the same place
namespace execution = itch::layout::order_executed;
static_assert(execution::ref.offset == itch::layout::order_executed_with_price::ref.offset);
static_assert(execution::executed_shares.offset ==
              itch::layout::order_executed_with_price::executed_shares.offset);

OrderId named_order(const DaySlot& slot) noexcept {
    return OrderId{read(std::span(slot.message), execution::ref)};
}

// The number an Order Replace gives the order that takes the old one's place
OrderId new_order(const DaySlot& slot) noexcept {
    return OrderId{read(std::span(slot.message), itch::layout::order_replace::new_ref)};
}

Quantity executed_shares(const DaySlot& slot) noexcept {
    return Quantity{read(std::span(slot.message), execution::executed_shares)};
}

// An execution that is not printable belongs to an auction
bool is_printable_execution(const DaySlot& slot) noexcept {
    return slot.type() == itch::ItchType::order_executed ||
           (slot.type() == itch::ItchType::order_executed_with_price &&
            read(std::span(slot.message), itch::layout::order_executed_with_price::printable) ==
                itch::Printable::yes);
}

// A trading state and a system event can cancel orders of ours, so they count too
bool can_change_a_book(itch::ItchType type) noexcept {
    switch (type) {
    case itch::ItchType::add_order:
    case itch::ItchType::add_order_mpid:
    case itch::ItchType::order_executed:
    case itch::ItchType::order_executed_with_price:
    case itch::ItchType::order_cancel:
    case itch::ItchType::order_delete:
    case itch::ItchType::order_replace:
    case itch::ItchType::stock_trading_action:
    case itch::ItchType::system_event:
        return true;
    default:
        return false;
    }
}

dhft::Side book_side(itch::Side side) noexcept {
    return side == itch::Side::buy ? dhft::Side::Buy : dhft::Side::Sell;
}

itch::Side message_side(dhft::Side side) noexcept {
    return side == dhft::Side::Buy ? itch::Side::buy : itch::Side::sell;
}

std::uint32_t message_shares(Quantity quantity) noexcept {
    return static_cast<std::uint32_t>(quantity.v);
}

// How many messages early to fetch an order's place in the index, and then the order it leads to
constexpr std::size_t entry_distance = 16;
constexpr std::size_t order_distance = 8;

// Starts fetching what later messages will touch, so it is in the cache when they are played
void look_ahead(DayRing& day, const dhft::Market& market) noexcept {
    if (const DaySlot* slot = day.ahead(entry_distance)) {
        market.prefetch_entry(named_order(*slot));
        if (slot->type() == itch::ItchType::order_replace) {
            market.prefetch_entry(new_order(*slot));
        }
    }
    if (const DaySlot* slot = day.ahead(order_distance)) {
        market.prefetch_order(named_order(*slot));
    }
}

// Plays one message. What it publishes about an order comes from the book and not from the
// message, so a book that has gone wrong shows in the output
struct Play {
    dhft::Market& market;
    Outbox& outbox;
    StockFlags& trading;
    platform::Ticks made;
    // The message being played, as the file has it
    const DaySlot* slot = nullptr;
    // What the arriving order can still take
    Quantity left{};

    void on(const itch::AddOrder& message) { add(message); }
    void on(const itch::AddOrderMpid& message) { add(message); }

    void on(const itch::OrderExecuted& message) {
        if (const auto order = market.find(OrderId{message.ref})) {
            fill(message, order->price);
        }
    }

    void on(const itch::OrderExecutedWithPrice& message) {
        if (message.printable == itch::Printable::yes) {
            fill(message, dhft::Price{message.execution_price.value});
        } else {
            market.fill_only(OrderId{message.ref}, Quantity{message.executed_shares},
                             [&](const dhft::Fill& done) { publish(message, done); });
        }
    }

    void on(const itch::OrderCancel& message) {
        const auto before = market.find(OrderId{message.ref});
        const auto after = market.reduce(OrderId{message.ref}, Quantity{message.cancelled_shares});
        if (!before || !after) {
            return;
        }
        if (after->quantity.positive()) {
            itch::OrderCancel out = message;
            out.ref = after->id.v;
            out.locate = after->stock;
            out.cancelled_shares = message_shares(before->quantity - after->quantity);
            outbox.publish(out, made);
        } else {
            outbox.publish(itch::OrderDelete{.time = message.time, .ref = after->id.v,
                                             .locate = after->stock,
                                             .tracking = message.tracking},
                           made);
        }
    }

    void on(const itch::OrderDelete& message) {
        if (const auto order = market.remove(OrderId{message.ref})) {
            itch::OrderDelete out = message;
            out.ref = order->id.v;
            out.locate = order->stock;
            outbox.publish(out, made);
        }
    }

    void on(const itch::OrderReplace& message) {
        const auto old = market.remove(OrderId{message.old_ref});
        if (!old) {
            return;
        }
        market.place({.id = OrderId{message.new_ref},
                      .stock = old->stock,
                      .side = old->side,
                      .price = dhft::Price{message.price.value},
                      .quantity = Quantity{message.shares},
                      .owner = old->owner});
        if (const auto rested = market.find(OrderId{message.new_ref})) {
            itch::OrderReplace out = message;
            out.old_ref = old->id.v;
            out.new_ref = rested->id.v;
            out.locate = rested->stock;
            out.price.value = rested->price.ticks;
            out.shares = message_shares(rested->quantity);
            outbox.publish(out, made);
        }
    }

    void on(const itch::StockTradingAction& message) {
        trading[message.locate] = message.trading_state == itch::TradingState::trading;
        outbox.publish(message, made);
    }

    // Types that change no book come here only to have their length checked
    template <class Other>
    void on(const Other& /*message*/) {
        outbox.publish(*slot, made);
    }

private:
    template <class Add>
    void add(const Add& message) {
        market.place({.id = OrderId{message.ref},
                      .stock = message.locate,
                      .side = book_side(message.side),
                      .price = dhft::Price{message.price.value},
                      .quantity = Quantity{message.shares},
                      .owner = 0});
        if (const auto rested = market.find(OrderId{message.ref})) {
            Add out = message;
            out.ref = rested->id.v;
            out.locate = rested->stock;
            out.price.value = rested->price.ticks;
            out.shares = message_shares(rested->quantity);
            out.side = message_side(rested->side);
            outbox.publish(out, made);
        }
    }

    template <class Executed>
    void fill(const Executed& message, dhft::Price traded) {
        const auto on_fill = [&](const dhft::Fill& done) { publish(message, done); };
        const dhft::Market::Named result = market.fill_named(
            OrderId{message.ref}, Quantity{message.executed_shares}, traded, left, on_fill);
        left = result.left;
    }

    template <class Executed>
    void publish(Executed message, const dhft::Fill& done) {
        message.ref = done.resting.v;
        message.executed_shares = message_shares(done.quantity);
        outbox.publish(message, made);
    }
};

}  // namespace

std::optional<ArrivingOrder> arriving_order(DayRing& day, const dhft::Market& market) noexcept {
    DARKSTAR_ASSERT(day.front() != nullptr && is_printable_execution(*day.front()));
    const DaySlot& first = *day.front();
    ArrivingOrder order{.slots = 1, .size = {}};
    const auto resting = market.find(named_order(first));
    if (!resting) {
        return order;
    }
    order.size = std::min(executed_shares(first), resting->quantity);

    for (std::size_t place = 1;; ++place) {
        const DaySlot* slot = day.ahead(place);
        if (slot == nullptr) {
            // Only playing it could make room for its end, so waiting would last for ever
            if (place == day.capacity()) {
                platform::assertion_failed("the day ring is shorter than an arriving order",
                                           __FILE__, __LINE__);
            }
            return std::nullopt;
        }
        if (slot->length == 0 || slot->time() != first.time()) {
            return order;
        }
        if (is_printable_execution(*slot)) {
            const auto next = market.find(named_order(*slot));
            if (!next) {
                continue;
            }
            if (next->stock != resting->stock || next->side != resting->side) {
                return order;
            }
            order.slots = place + 1;
            order.size = order.size + std::min(executed_shares(*slot), next->quantity);
        } else if (can_change_a_book(slot->type())) {
            return order;
        }
    }
}

std::size_t Replayer::play(DayRing& day, platform::Ticks now, std::size_t limit) {
    Play play{.market = market_, .outbox = outbox_, .trading = trading_, .made = now};
    std::size_t played = 0;
    while (played < limit && !outbox_.waiting()) {
        const DaySlot* next = day.front();
        if (next == nullptr || next->length == 0 || !clock_.due(next->time(), now)) {
            break;
        }
        std::size_t slots = 1;
        if (is_printable_execution(*next)) {
            const auto order = arriving_order(day, market_);
            if (!order) {
                break;
            }
            slots = order->slots;
            play.left = order->size;
        }
        clock_.played(next->time());
        for (played += slots; slots > 0; --slots) {
            look_ahead(day, market_);
            play.slot = day.front();
            const messages::Dispatch result = itch::dispatch_itch(play.slot->bytes(), play);
            if (result == messages::Dispatch::bad_size) {
                platform::assertion_failed("a day message has the wrong length", __FILE__,
                                           __LINE__);
            }
            if (result == messages::Dispatch::unknown_type) {
                outbox_.publish(*play.slot, now);
            }
            day.pop();
        }
    }
    return played;
}

}  // namespace darkstar::venue
