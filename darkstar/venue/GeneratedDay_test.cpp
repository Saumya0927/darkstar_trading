#include "darkstar/venue/GeneratedDay_test.h"

#include "darkstar/messages/DayReader.h"
#include "darkstar/messages/Itch.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace darkstar::venue {
namespace {

// Reads a day as a receiver would, with the plainest books that can tell whether it makes sense
class PlainReader {
public:
    std::vector<std::string> wrong;
    std::map<std::string, std::uint64_t> seen;

    void read(std::span<const std::byte> message) {
        if (itch::dispatch_itch(message, *this) != messages::Dispatch::handled) {
            wrong.emplace_back("a message that is not one of the types a day is made of");
        }
        ++messages_;
    }
    [[nodiscard]] bool empty() const { return orders_.empty(); }

    void on(const itch::SystemEvent& m) {
        in_time(m.time);
        group_.clear();
        ++seen[std::string("event ") + static_cast<char>(m.event_code)];
    }
    void on(const itch::StockDirectory& m) {
        in_time(m.time);
        listed_[m.locate] = true;
    }
    void on(const itch::StockTradingAction& m) {
        in_time(m.time);
        group_.clear();
        check(listed_[m.locate], "a trading state of an unlisted stock");
        const bool trades = m.trading_state == itch::TradingState::trading;
        seen["halt"] += trading_[m.locate] && !trades ? 1 : 0;
        seen["reopening with a crossed book"] += trades && crossed(m.locate) ? 1 : 0;
        trading_[m.locate] = trades;
        has_state_[m.locate] = true;
    }
    void on(const itch::AddOrder& m) { add(m.time, m.ref, m.locate, m.side, m.price, m.shares); }
    void on(const itch::AddOrderMpid& m) {
        ++seen["attribution"];
        add(m.time, m.ref, m.locate, m.side, m.price, m.shares);
    }
    void on(const itch::OrderExecuted& m) { execute(m, true); }
    void on(const itch::OrderExecutedWithPrice& m) {
        const bool printable = m.printable == itch::Printable::yes;
        ++seen[printable ? "execution with its own price" : "auction execution"];
        execute(m, printable);
    }
    void on(const itch::OrderCancel& m) {
        in_time(m.time);
        group_.clear();
        ++seen["cancel"];
        if (Order* order = named(m.ref, m.locate)) {
            check(0 < m.cancelled_shares && m.cancelled_shares < order->shares,
                  "a cancel that takes nothing or everything");
            order->shares -= m.cancelled_shares;
        }
    }
    void on(const itch::OrderDelete& m) {
        in_time(m.time);
        group_.clear();
        ++seen["delete"];
        named(m.ref, m.locate);
        orders_.erase(m.ref);
    }
    void on(const itch::OrderReplace& m) {
        ++seen["replace"];
        if (const Order* old = named(m.old_ref, m.locate)) {
            const itch::Side side = old->side;
            orders_.erase(m.old_ref);
            add(m.time, m.new_ref, m.locate, side, m.price, m.shares);
        }
    }
    void on(const itch::Trade& m) {
        in_time(m.time);
        // Counted once an execution of the same arriving order follows
        hidden_inside_ = !group_.empty() && m.time == group_time_ && m.locate == group_stock_;
    }
    void on(const itch::CrossTrade& m) {
        in_time(m.time);
        ++seen["cross"];
        check(!crossed(m.locate), "a book that is still crossed after its auction");
    }
    void on(const itch::NetOrderImbalance& m) {
        in_time(m.time);
        ++seen["imbalance"];
    }

private:
    struct Order {
        std::int64_t price;
        std::uint32_t shares;
        std::uint16_t stock;
        itch::Side side;
    };

    void check(bool fine, const char* problem) {
        if (!fine) {
            wrong.push_back(std::string(problem) + " at message " + std::to_string(messages_));
        }
    }
    void in_time(messages::DayNanos time) {
        check(time >= time_, "a time that goes back");
        time_ = time;
    }
    Order* named(std::uint64_t ref, std::uint16_t stock) {
        const auto found = orders_.find(ref);
        check(found != orders_.end() && found->second.stock == stock, "an order that is not there");
        return found == orders_.end() ? nullptr : &found->second;
    }
    // Looks at every order, which is slow and cannot be wrong
    bool crossed(std::uint16_t stock) const {
        std::int64_t bid = 0;
        std::int64_t ask = std::int64_t{1} << 40;
        for (const auto& [ref, order] : orders_) {
            if (order.stock == stock && order.side == itch::Side::buy) {
                bid = std::max(bid, order.price);
            } else if (order.stock == stock) {
                ask = std::min(ask, order.price);
            }
        }
        return bid >= ask;
    }
    void add(messages::DayNanos time, std::uint64_t ref, std::uint16_t stock, itch::Side side,
             messages::Price price, std::uint32_t shares) {
        in_time(time);
        group_.clear();
        check(has_state_[stock], "an order in a stock without a trading state");
        check(shares > 0 && price.value > 0, "an order of nothing");
        check(ref > last_ref_, "an order number used before");
        last_ref_ = std::max(last_ref_, ref);
        const bool was_crossed = crossed(stock);
        orders_[ref] = {.price = price.value, .shares = shares, .stock = stock, .side = side};
        check(!trading_[stock] || was_crossed || !crossed(stock), "a trading stock that crosses");
    }
    template <class Executed>
    void execute(const Executed& m, bool printable) {
        in_time(m.time);
        Order* order = named(m.ref, m.locate);
        if (order == nullptr) {
            return;
        }
        check(0 < m.executed_shares && m.executed_shares <= order->shares,
              "an execution of more than the order holds");
        if (!printable || m.time != group_time_ || m.locate != group_stock_ ||
            order->side != group_side_) {
            group_.clear();
        }
        const bool inside = !group_.empty();
        if (printable) {
            check(group_.insert(m.ref).second, "an arriving order that names one order twice");
        }
        seen["several executions of one arriving order"] += group_.size() == 2 ? 1 : 0;
        seen["five executions of one arriving order"] += group_.size() == 5 ? 1 : 0;
        seen["hidden trade inside an arriving order"] += inside && hidden_inside_ ? 1 : 0;
        hidden_inside_ = false;
        group_time_ = m.time;
        group_stock_ = m.locate;
        group_side_ = order->side;
        order->shares -= m.executed_shares;
        if (order->shares == 0) {
            orders_.erase(m.ref);
        }
    }

    std::map<std::uint64_t, Order> orders_;
    std::map<std::uint16_t, bool> listed_;
    std::map<std::uint16_t, bool> has_state_;
    std::map<std::uint16_t, bool> trading_;
    messages::DayNanos time_{};
    messages::DayNanos group_time_{};
    std::set<std::uint64_t> group_;  // the orders the arriving order has named
    std::uint64_t last_ref_ = 0;
    std::uint64_t messages_ = 0;
    std::uint16_t group_stock_ = 0;
    itch::Side group_side_{};
    bool hidden_inside_ = false;
};

TEST(GeneratedDay, MakesSenseAndHoldsEverySituation) {
    std::map<std::string, std::uint64_t> seen;
    for (std::uint64_t seed = 1; seed <= 200; ++seed) {
        const std::vector<std::byte> day = generated_day(seed, {.stocks = 4, .changes = 200});
        const auto reader = std::make_unique<messages::DayReader>();
        PlainReader plain;
        reader->feed(day, [&](std::span<const std::byte> message) { plain.read(message); });
        ASSERT_FALSE(reader->failed());
        ASSERT_EQ(reader->pending(), 0U);
        ASSERT_EQ(plain.wrong, std::vector<std::string>{}) << "seed " << seed;
        ASSERT_TRUE(plain.empty()) << "seed " << seed;
        for (const auto& [what, times] : plain.seen) {
            seen[what] += times;
        }
    }
    for (const char* what :
         {"event O", "event S", "event Q", "event M", "event E", "event C", "halt",
          "reopening with a crossed book", "attribution", "execution with its own price",
          "auction execution", "cancel", "delete", "replace", "cross", "imbalance",
          "several executions of one arriving order", "five executions of one arriving order",
          "hidden trade inside an arriving order"}) {
        EXPECT_GE(seen[what], 100U) << what;
    }
}

TEST(GeneratedDay, DependsOnTheSeedAlone) {
    EXPECT_EQ(generated_day(1, {}), generated_day(1, {}));
    EXPECT_NE(generated_day(1, {}), generated_day(2, {}));
}

}  // namespace
}  // namespace darkstar::venue
