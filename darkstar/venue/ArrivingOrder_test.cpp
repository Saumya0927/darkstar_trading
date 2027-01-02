#include "darkstar/venue/Replayer.h"

#include "darkstar/venue/ReplayRig_test.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

namespace darkstar::venue {
namespace {

using dhft::OrderId;
using dhft::Quantity;
using dhft::Side;

constexpr messages::DayNanos at{36'002'560'956'648};
constexpr messages::DayNanos later{at.value + 1};

itch::OrderExecuted executed(std::uint64_t ref, std::uint32_t shares = 100,
                             messages::DayNanos time = at, std::uint16_t stock = 1) {
    return {.time = time, .ref = ref, .match = ref + 1'000, .executed_shares = shares,
            .locate = stock, .tracking = 0};
}

itch::OrderExecutedWithPrice executed_at(std::uint64_t ref, itch::Printable printable) {
    return {.time = at, .ref = ref, .match = ref + 1'000, .execution_price = {3'222'500},
            .executed_shares = 100, .locate = 1, .tracking = 0, .printable = printable};
}

itch::Trade hidden_trade(messages::DayNanos time = at) {
    return {.time = time, .price = {3'222'550}, .match = 5, .shares = 7, .locate = 1,
            .tracking = 0, .side = itch::Side::buy, .stock = {}};
}

// GoogleTest prints a pair's numbers, and only the bytes of a struct it does not know
using Found = std::optional<std::pair<std::size_t, std::int64_t>>;

Found order(std::size_t slots, std::int64_t size) { return std::pair{slots, size}; }

Found find_in(ReplayRig& rig) {
    const auto found = arriving_order(rig.day, rig.market);
    return found ? order(found->slots, found->size.v) : std::nullopt;
}

// An order of 100 shares
void rest_in(ReplayRig& rig, std::uint64_t id, dhft::StockId stock, Side side, std::int64_t price) {
    rig.market.place({.id = OrderId{id}, .stock = stock, .side = side, .price = {price},
                      .quantity = Quantity{100}, .owner = 0});
}

// Sells 1 to 4 in stock 1, a bid 5 there, and a sell 6 in stock 2
class ArrivingOrderTest : public testing::Test {
protected:
    ArrivingOrderTest() {
        for (std::uint64_t id = 1; id <= 4; ++id) {
            rest_in(rig, id, 1, Side::Sell, 3'222'600);
        }
        rest_in(rig, 5, 1, Side::Buy, 3'222'500);
        rest_in(rig, 6, 2, Side::Sell, 1'000'000);
    }
    Found found() { return find_in(rig); }

    ReplayRig rig;
};

TEST_F(ArrivingOrderTest, TakesExecutionsOfOneStockTimeAndSide) {
    rig.give(executed(1), executed(2), executed(3, 40), executed(4, 100, later));
    EXPECT_EQ(found(), order(3, 240));
}

TEST_F(ArrivingOrderTest, OneExecutionIsOneToo) {
    rig.give(executed(1, 30), executed(2, 100, later));
    EXPECT_EQ(found(), order(1, 30));
}

TEST_F(ArrivingOrderTest, CountsAPrintableExecutionWithPrice) {
    rig.give(executed_at(1, itch::Printable::yes), executed(2), executed(3, 100, later));
    EXPECT_EQ(found(), order(2, 200));
}

TEST_F(ArrivingOrderTest, AMessageThatChangesNoBookStandsInsideButNotAfter) {
    rig.give(executed(1), hidden_trade(), executed(2), hidden_trade(), hidden_trade(),
             executed(3, 100, later));
    EXPECT_EQ(found(), order(3, 200));
}

TEST_F(ArrivingOrderTest, AnotherStockOrSideEndsIt) {
    rig.give(executed(1), executed(6, 100, at, 2), executed(2), executed(3, 100, later));
    EXPECT_EQ(found(), order(1, 100));
    ReplayRig other;
    rest_in(other, 1, 1, Side::Sell, 3'222'600);
    rest_in(other, 5, 1, Side::Buy, 3'222'500);
    other.give(executed(1), executed(5), executed(2, 100, later));
    EXPECT_EQ(find_in(other), order(1, 100));
}

// Each type that changes a book, or can cancel orders of ours, in the middle of two executions
TEST_F(ArrivingOrderTest, AMessageThatChangesABookEndsIt) {
    const auto ends = [](const auto& between) {
        ReplayRig rig;
        for (std::uint64_t id = 1; id <= 3; ++id) {
            rest_in(rig, id, 1, Side::Sell, 3'222'600);
        }
        rig.give(executed(1), between, executed(2), executed(3, 100, later));
        EXPECT_EQ(find_in(rig), order(1, 100)) << text_of(bytes_of(between));
    };
    ends(itch::AddOrder{.time = at, .ref = 9, .price = {1}, .shares = 1, .locate = 1, .tracking = 0,
                        .side = itch::Side::buy, .stock = {}});
    ends(itch::AddOrderMpid{.time = at, .ref = 9, .price = {1}, .shares = 1, .locate = 1,
                            .tracking = 0, .side = itch::Side::buy, .stock = {},
                            .attribution = {}});
    ends(executed_at(3, itch::Printable::no));
    ends(itch::OrderCancel{.time = at, .ref = 3, .cancelled_shares = 1, .locate = 1,
                           .tracking = 0});
    ends(itch::OrderDelete{.time = at, .ref = 3, .locate = 1, .tracking = 0});
    ends(itch::OrderReplace{.time = at, .old_ref = 3, .new_ref = 9, .price = {1}, .shares = 1,
                            .locate = 1, .tracking = 0});
    ends(itch::StockTradingAction{.time = at, .locate = 1, .tracking = 0, .stock = {},
                                  .trading_state = itch::TradingState::halted, .reserved = {},
                                  .reason = {}});
    ends(itch::SystemEvent{.time = at, .locate = 0, .tracking = 0,
                           .event_code = itch::EventCode::end_of_market_hours});
}

// What we took from an order may leave it gone before the day names it
TEST_F(ArrivingOrderTest, AnExecutionWhoseOrderIsGoneNeitherStartsNorEndsIt) {
    rig.give(executed(99), executed(1), executed(98), executed(2), executed(3, 100, later));
    EXPECT_EQ(found(), order(1, 0));
    rig.day.pop();
    EXPECT_EQ(found(), order(3, 200));
}

TEST_F(ArrivingOrderTest, AnOrderCountsForNoMoreThanItHolds) {
    rig.market.reduce(OrderId{1}, Quantity{95});
    rig.market.reduce(OrderId{2}, Quantity{70});
    rig.give(executed(1), executed(2), executed(3, 100, later));
    EXPECT_EQ(found(), order(2, 5 + 30));
}

TEST_F(ArrivingOrderTest, WaitsForItsEnd) {
    rig.give(executed(1));
    EXPECT_EQ(found(), std::nullopt);
    rig.give(executed(2));
    EXPECT_EQ(found(), std::nullopt);
    rig.give(hidden_trade());
    EXPECT_EQ(found(), std::nullopt) << "a third execution may still come";
    rig.give(hidden_trade(later));
    EXPECT_EQ(found(), order(2, 200));
}

TEST_F(ArrivingOrderTest, TheEndOfTheDayEndsIt) {
    rig.give(executed(1), executed(2));
    rig.end_day();
    EXPECT_EQ(found(), order(2, 200));
}

// It would otherwise wait for ever, for room that only playing it can make
TEST(ArrivingOrderDeathTest, LongerThanTheRingEndsTheProgram) {
    GTEST_FLAG_SET(death_test_style, "threadsafe");
    ReplayRig rig(ReplayRig::Room{.day = 4, .published = 8});
    for (std::uint64_t id = 1; id <= 4; ++id) {
        rest_in(rig, id, 1, Side::Sell, 3'222'600);
        rig.give(executed(id));
    }
    EXPECT_DEATH(static_cast<void>(arriving_order(rig.day, rig.market)),
                 "the day ring is shorter than an arriving order");
}

}  // namespace
}  // namespace darkstar::venue
