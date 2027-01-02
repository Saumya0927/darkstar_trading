#include "darkstar/venue/Replayer.h"

#include "darkstar/messages/DayReader.h"
#include "darkstar/venue/GeneratedDay_test.h"
#include "darkstar/venue/ReplayRig_test.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace darkstar::venue {
namespace {

using dhft::OrderId;
using dhft::Side;
using messages::DayNanos;

constexpr messages::Symbol aapl{'A', 'A', 'P', 'L', ' ', ' ', ' ', ' '};

// 300 shares for sale at $322.26, as order 7 of stock 13
constexpr itch::AddOrder sell{.time = {36'000'000'000'001}, .ref = 7, .price = {3'222'600},
                              .shares = 300, .locate = 13, .tracking = 2, .side = itch::Side::sell,
                              .stock = aapl};
constexpr DayNanos then{36'000'000'000'500};

dhft::Resting resting(std::uint64_t ref, Side side, std::int64_t price, std::int64_t shares) {
    return {.id = OrderId{ref}, .stock = 13, .side = side, .price = {price},
                         .quantity = {shares}, .owner = 0};
}

// Already holds the sell order, with everything published so far taken away
class ReplayerTest : public testing::Test {
protected:
    ReplayerTest() {
        rig.give(sell);
        rig.play();
        rig.published();
    }
    // Plays one message, which the end of the day follows
    template <class Message>
    std::vector<std::string> play(const Message& message) {
        rig.give(message);
        rig.end_day();
        EXPECT_EQ(rig.play(), 1U);
        rig.day.pop();
        return rig.published();
    }
    ReplayRig rig;
};

TEST(Replayer, AddOrderRestsAndIsPublished) {
    ReplayRig rig;
    const itch::AddOrderMpid buy{.time = {36'000'000'000'002}, .ref = 8, .price = {3'222'500},
                                 .shares = 50, .locate = 13, .tracking = 4,
                                 .side = itch::Side::buy, .stock = aapl,
                                 .attribution = {'G', 'S', 'C', 'O'}};
    rig.give(sell, buy);
    EXPECT_EQ(rig.play(), 2U);
    EXPECT_EQ(rig.published(), texts(sell, buy));
    EXPECT_EQ(rig.market.find(OrderId{7}), resting(7, Side::Sell, 3'222'600, 300));
    EXPECT_EQ(rig.market.find(OrderId{8}), resting(8, Side::Buy, 3'222'500, 50));
}

TEST_F(ReplayerTest, OrderExecutedFillsTheNamedOrder) {
    const itch::OrderExecuted part{.time = then, .ref = 7, .match = 55, .executed_shares = 120,
                                   .locate = 13, .tracking = 6};
    EXPECT_EQ(play(part), texts(part));
    EXPECT_EQ(rig.market.find(OrderId{7}), resting(7, Side::Sell, 3'222'600, 180));
    const itch::OrderExecuted rest{.time = then, .ref = 7, .match = 56, .executed_shares = 180,
                                   .locate = 13, .tracking = 6};
    EXPECT_EQ(play(rest), texts(rest)) << "an order filled whole has no Order Delete of its own";
    EXPECT_EQ(rig.market.find(OrderId{7}), std::nullopt);
}

// Orders of ours can leave an order with less than the day believes it has
TEST_F(ReplayerTest, AnExecutionIsPublishedWithWhatTheBookTraded) {
    rig.market.reduce(OrderId{7}, dhft::Quantity{200});
    itch::OrderExecuted whole{.time = then, .ref = 7, .match = 55, .executed_shares = 300,
                              .locate = 13, .tracking = 6};
    const auto published = play(whole);
    whole.executed_shares = 100;
    EXPECT_EQ(published, texts(whole));
    EXPECT_EQ(rig.market.find(OrderId{7}), std::nullopt);
}

TEST_F(ReplayerTest, OrderExecutedWithPriceKeepsItsPriceAndFlag) {
    for (const itch::Printable printable : {itch::Printable::yes, itch::Printable::no}) {
        const itch::OrderExecutedWithPrice part{
            .time = then, .ref = 7, .match = 55, .execution_price = {3'222'700},
            .executed_shares = 100, .locate = 13, .tracking = 6, .printable = printable};
        EXPECT_EQ(play(part), texts(part));
    }
    EXPECT_EQ(rig.market.find(OrderId{7}), resting(7, Side::Sell, 3'222'600, 100));
}

// The day names the order, and the one ahead of it in line keeps its place
TEST_F(ReplayerTest, AnExecutionMayPassOverTheFirstInLine) {
    itch::AddOrder second = sell;
    second.ref = 9;
    EXPECT_EQ(play(second), texts(second));
    const itch::OrderExecuted executed{.time = then, .ref = 9, .match = 55, .executed_shares = 300,
                                       .locate = 13, .tracking = 6};
    EXPECT_EQ(play(executed), texts(executed));
    EXPECT_EQ(rig.market.find(OrderId{7}), resting(7, Side::Sell, 3'222'600, 300));
    EXPECT_EQ(rig.market.find(OrderId{9}), std::nullopt);
}

TEST_F(ReplayerTest, OneArrivingOrderTakesSeveralAndKeepsWhatStandsBetween) {
    itch::AddOrder second = sell;
    second.ref = 9;
    EXPECT_EQ(play(second), texts(second));
    const itch::OrderExecuted first_fill{.time = then, .ref = 7, .match = 55,
                                         .executed_shares = 300, .locate = 13, .tracking = 6};
    const itch::Trade hidden{.time = then, .price = {3'222'550}, .match = 56, .shares = 20,
                             .locate = 13, .tracking = 6, .side = itch::Side::buy, .stock = aapl};
    const itch::OrderExecuted second_fill{.time = then, .ref = 9, .match = 57,
                                          .executed_shares = 10, .locate = 13, .tracking = 6};
    rig.give(first_fill, hidden, second_fill);
    rig.end_day();
    EXPECT_EQ(rig.play(), 3U);
    EXPECT_EQ(rig.published(), texts(first_fill, hidden, second_fill));
    EXPECT_EQ(rig.market.find(OrderId{9}), resting(9, Side::Sell, 3'222'600, 290));
}

TEST_F(ReplayerTest, OrderCancelTakesSharesAway) {
    const itch::OrderCancel part{.time = then, .ref = 7, .cancelled_shares = 100, .locate = 13,
                                 .tracking = 6};
    EXPECT_EQ(play(part), texts(part));
    EXPECT_EQ(rig.market.find(OrderId{7}), resting(7, Side::Sell, 3'222'600, 200));
}

TEST_F(ReplayerTest, OrderCancelThatLeavesNothingIsPublishedAsADelete) {
    EXPECT_EQ(play(itch::OrderCancel{.time = then, .ref = 7, .cancelled_shares = 300, .locate = 13,
                                     .tracking = 6}),
              texts(itch::OrderDelete{.time = then, .ref = 7, .locate = 13, .tracking = 6}));
    EXPECT_EQ(rig.market.find(OrderId{7}), std::nullopt);
}

TEST_F(ReplayerTest, OrderDeleteTakesItOut) {
    const itch::OrderDelete gone{.time = then, .ref = 7, .locate = 13, .tracking = 6};
    EXPECT_EQ(play(gone), texts(gone));
    EXPECT_EQ(rig.market.find(OrderId{7}), std::nullopt);
}

TEST_F(ReplayerTest, OrderReplaceKeepsTheSideAndLosesItsPlace) {
    itch::AddOrder second = sell;
    second.ref = 9;
    play(second);
    const itch::OrderReplace replace{.time = then, .old_ref = 7, .new_ref = 10,
                                     .price = {3'222'600}, .shares = 500, .locate = 13,
                                     .tracking = 6};
    EXPECT_EQ(play(replace), texts(replace));
    EXPECT_EQ(rig.market.find(OrderId{7}), std::nullopt);
    EXPECT_EQ(rig.market.line(13, Side::Sell),
              (std::vector{resting(9, Side::Sell, 3'222'600, 300),
                           resting(10, Side::Sell, 3'222'600, 500)}));
}

// What we took may leave an order gone before the day has finished with it
TEST_F(ReplayerTest, AMessageAboutAGoneOrderPublishesNothing) {
    const std::vector<std::string> nothing;
    EXPECT_EQ(play(itch::OrderExecuted{.time = then, .ref = 99, .match = 1, .executed_shares = 10,
                                       .locate = 13, .tracking = 0}),
              nothing);
    EXPECT_EQ(play(itch::OrderExecutedWithPrice{.time = then, .ref = 99, .match = 1,
                                                .execution_price = {3'222'600},
                                                .executed_shares = 10, .locate = 13, .tracking = 0,
                                                .printable = itch::Printable::no}),
              nothing);
    EXPECT_EQ(play(itch::OrderCancel{.time = then, .ref = 99, .cancelled_shares = 1, .locate = 13,
                                     .tracking = 0}),
              nothing);
    EXPECT_EQ(play(itch::OrderDelete{.time = then, .ref = 99, .locate = 13, .tracking = 0}),
              nothing);
    EXPECT_EQ(play(itch::OrderReplace{.time = then, .old_ref = 99, .new_ref = 100,
                                      .price = {3'222'600}, .shares = 1, .locate = 13,
                                      .tracking = 0}),
              nothing);
    EXPECT_EQ(rig.market.find(OrderId{100}), std::nullopt);
    EXPECT_EQ(rig.market.find(OrderId{7}), resting(7, Side::Sell, 3'222'600, 300));
}

TEST_F(ReplayerTest, TradingFollowsTheStocksLastState) {
    EXPECT_FALSE(rig.replayer.trading(13)) << "a stock without a state is not trading";
    for (const auto& [state, trading] :
         {std::pair{itch::TradingState::trading, true}, {itch::TradingState::halted, false},
          {itch::TradingState::quotation_only, false}, {itch::TradingState::trading, true},
          {itch::TradingState::paused, false}}) {
        const itch::StockTradingAction action{.time = then, .locate = 13, .tracking = 1,
                                              .stock = aapl, .trading_state = state,
                                              .reserved = {' '}, .reason = {'T', '1', ' ', ' '}};
        EXPECT_EQ(play(action), texts(action));
        EXPECT_EQ(rig.replayer.trading(13), trading) << static_cast<char>(state);
        EXPECT_FALSE(rig.replayer.trading(14));
    }
}

// Our own machines' orders carry an owner, and their numbers are out of the day's reach
constexpr OrderId ours{std::uint64_t{1} << 62};

// The order number and the shares of every execution published
std::vector<std::pair<std::uint64_t, std::uint32_t>> executions(ReplayRig& rig) {
    std::vector<std::pair<std::uint64_t, std::uint32_t>> out;
    for (const PublishedSlot* slot = rig.ring.front(); slot != nullptr; slot = rig.ring.front()) {
        out.emplace_back(read(std::span(slot->message), itch::layout::order_executed::ref),
                         read(std::span(slot->message),
                              itch::layout::order_executed::executed_shares));
        rig.ring.pop();
    }
    return out;
}

// A buyer of 200 meets 100 of ours first, so the last in line goes without
TEST(ReplayerWithOurs, AnArrivingOrderTakesNoMoreThanItsSize) {
    ReplayRig rig;
    rig.market.place({.id = ours, .stock = 13, .side = Side::Sell, .price = {3'222'600},
                      .quantity = {100}, .owner = 1});
    std::vector<itch::OrderExecuted> buys;
    for (const std::uint64_t ref : {7U, 8U}) {
        rig.market.place({.id = OrderId{ref}, .stock = 13, .side = Side::Sell,
                          .price = {3'222'600}, .quantity = {100}, .owner = 0});
        buys.push_back({.time = then, .ref = ref, .match = ref, .executed_shares = 100,
                        .locate = 13, .tracking = 0});
    }
    rig.give(buys[0], buys[1]);
    rig.end_day();
    EXPECT_EQ(rig.play(), 2U);
    EXPECT_EQ(executions(rig), (std::vector<std::pair<std::uint64_t, std::uint32_t>>{
                                   {ours.v, 100}, {7, 100}}));
}

// Ours trades only when its price is at least as good as the price the day traded at
TEST(ReplayerWithOurs, TheTradedPriceIsTheOrdersOrTheMessages) {
    const auto first_to_trade = [](const auto& execution, std::int64_t our_price) {
        ReplayRig rig;
        rig.market.place({.id = ours, .stock = 13, .side = Side::Sell, .price = {our_price},
                          .quantity = {100}, .owner = 1});
        rig.give(sell);
        rig.play();
        rig.published();
        rig.give(execution);
        rig.end_day();
        rig.play();
        return executions(rig).at(0).first;
    };
    const itch::OrderExecuted at_its_price{.time = then, .ref = 7, .match = 1,
                                           .executed_shares = 100, .locate = 13, .tracking = 0};
    EXPECT_EQ(first_to_trade(at_its_price, sell.price.value), ours.v);
    const itch::OrderExecutedWithPrice lower{
        .time = then, .ref = 7, .match = 1, .execution_price = {sell.price.value - 100},
        .executed_shares = 100, .locate = 13, .tracking = 0, .printable = itch::Printable::yes};
    EXPECT_EQ(first_to_trade(lower, sell.price.value - 100), ours.v);
    EXPECT_EQ(first_to_trade(lower, sell.price.value - 99), 7U);
}

TEST(Replayer, SaysWhenEachMessageWasMade) {
    ReplayRig rig;
    const itch::SystemEvent passed_on{.time = then, .locate = 0, .tracking = 0,
                                      .event_code = itch::EventCode::start_of_market_hours};
    rig.give(sell, passed_on);
    EXPECT_EQ(rig.play(123), 2U);
    for (int message = 0; message < 2; ++message) {
        ASSERT_NE(rig.ring.front(), nullptr);
        EXPECT_EQ(rig.ring.front()->made, 123U);
        rig.ring.pop();
    }
}

// Before its first trading state a stock's book may cross, and nothing trades
TEST(Replayer, StockWithoutAStateIsNotTrading) {
    ReplayRig rig;
    itch::AddOrder buy = sell;
    buy.ref = 8;
    buy.side = itch::Side::buy;
    buy.price.value = sell.price.value + 100;
    rig.give(sell, buy);
    EXPECT_EQ(rig.play(), 2U);
    EXPECT_EQ(rig.published(), texts(sell, buy));
    EXPECT_FALSE(rig.replayer.trading(13));
}

// The stock a message names is the book's, as the side and price are
TEST_F(ReplayerTest, PublishesTheStockTheOrderRestsIn) {
    itch::OrderCancel cancel{.time = then, .ref = 7, .cancelled_shares = 1, .locate = 99,
                             .tracking = 0};
    itch::OrderReplace replace{.time = then, .old_ref = 7, .new_ref = 8, .price = {3'222'600},
                               .shares = 2, .locate = 99, .tracking = 0};
    itch::OrderDelete gone{.time = then, .ref = 8, .locate = 99, .tracking = 0};
    const auto published = [&] {
        rig.give(cancel, replace, gone);
        EXPECT_EQ(rig.play(), 3U);
        return rig.published();
    }();
    cancel.locate = replace.locate = gone.locate = 13;
    EXPECT_EQ(published, texts(cancel, replace, gone));
}

// Every byte differs, so a byte that is dropped or moved shows
template <class Message>
DaySlot filled() {
    std::array<std::byte, Message::bytes> bytes{};
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        bytes[i] = static_cast<std::byte>(0x81 + i);
    }
    bytes[0] = static_cast<std::byte>(Message::type);
    return day_slot(bytes);
}

TEST_F(ReplayerTest, EveryOtherTypeIsPublishedAsItIs) {
    const auto unchanged = [this]<class... Message>() {
        (rig.push(filled<Message>()), ...);
        EXPECT_EQ(rig.play(), sizeof...(Message));
        EXPECT_EQ(rig.published(), (std::vector{text_of(filled<Message>().bytes())...}));
    };
    unchanged.operator()<itch::SystemEvent, itch::StockDirectory, itch::RegShoRestriction,
                         itch::MarketParticipantPosition, itch::MwcbDeclineLevel, itch::MwcbStatus,
                         itch::IpoQuotingPeriodUpdate, itch::LuldAuctionCollar,
                         itch::OperationalHalt, itch::Trade, itch::CrossTrade, itch::BrokenTrade,
                         itch::NetOrderImbalance, itch::RetailPriceImprovement,
                         itch::DirectListingPriceDiscovery>();
}

TEST_F(ReplayerTest, WaitsUntilAMessageIsDue) {
    constexpr DayNanos open{34'200'000'000'000};
    ReplayRig timed(DayClock(Pace::real, open, 2'400'000'000));
    itch::AddOrder order = sell;
    order.time = DayNanos{open.value - 1};
    timed.give(order);
    order.time = DayNanos{open.value + 1'000};
    order.ref = 8;
    timed.give(order);
    EXPECT_EQ(timed.play(0), 1U) << "what comes before the window is due at once";
    timed.clock.begin_window(500);
    EXPECT_EQ(timed.clock.now(500), open);
    EXPECT_EQ(timed.play(500 + 2'399), 0U);
    EXPECT_EQ(timed.play(500 + 2'400), 1U);
    EXPECT_EQ(timed.published().size(), 2U);
}

TEST_F(ReplayerTest, TellsTheClockWhatItPlayed) {
    play(itch::OrderDelete{.time = then, .ref = 7, .locate = 13, .tracking = 6});
    EXPECT_EQ(rig.clock.now(0), then);
}

TEST_F(ReplayerTest, StopsAtTheLimitButNeverInsideAnArrivingOrder) {
    for (std::uint64_t ref = 20; ref < 30; ++ref) {
        itch::AddOrder order = sell;
        order.ref = ref;
        rig.give(order);
    }
    for (std::uint64_t ref = 20; ref < 24; ++ref) {
        rig.give(itch::OrderExecuted{.time = then, .ref = ref, .match = ref, .executed_shares = 300,
                                     .locate = 13, .tracking = 0});
    }
    rig.end_day();
    EXPECT_EQ(rig.play(0, 4), 4U);
    EXPECT_EQ(rig.play(0, 7), 10U) << "6 more, and then the whole arriving order of 4";
    EXPECT_EQ(rig.play(0, 7), 0U);
}

TEST_F(ReplayerTest, PlaysNothingOfAnArrivingOrderUntilItsEndHasCome) {
    const itch::OrderExecuted executed{.time = then, .ref = 7, .match = 1, .executed_shares = 300,
                                       .locate = 13, .tracking = 0};
    rig.give(executed);
    EXPECT_EQ(rig.play(), 0U);
    EXPECT_EQ(rig.market.find(OrderId{7}), resting(7, Side::Sell, 3'222'600, 300));
    rig.end_day();
    EXPECT_EQ(rig.play(), 1U);
    EXPECT_EQ(rig.published(), texts(executed));
}

// The end stays at the front, where the venue finds it
TEST_F(ReplayerTest, StopsAtTheEndOfTheDay) {
    rig.end_day();
    EXPECT_EQ(rig.play(), 0U);
    ASSERT_NE(rig.day.front(), nullptr);
    EXPECT_EQ(rig.day.front()->length, 0U);
}

TEST(Replayer, PlaysNothingNewWhileTheOutboxWaits) {
    ReplayRig rig(ReplayRig::Room{.day = 16, .published = 2});
    std::vector<std::string> all;
    for (std::uint64_t ref = 1; ref <= 6; ++ref) {
        itch::AddOrder order = sell;
        order.ref = ref;
        rig.give(order);
        all.push_back(text_of(bytes_of(order)));
    }
    EXPECT_EQ(rig.play(), 3U) << "the third has to wait in the outbox";
    EXPECT_EQ(rig.play(), 0U);
    std::vector<std::string> got;
    for (int round = 0; round < 6; ++round) {
        for (const std::string& message : rig.published()) {
            got.push_back(message);
        }
        if (rig.outbox.empty_into_rings()) {
            rig.play();
        }
    }
    EXPECT_EQ(got, all);
}

// A copy would publish waiting messages twice, or follow the trading states on its own
static_assert(!std::is_copy_constructible_v<Outbox> && !std::is_copy_assignable_v<Outbox>);
static_assert(!std::is_copy_constructible_v<Replayer> && !std::is_copy_assignable_v<Replayer>);

TEST(ReplayerDeathTest, AMessageOfTheWrongLengthEndsTheProgram) {
    GTEST_FLAG_SET(death_test_style, "threadsafe");
    const itch::Trade not_read{.time = then, .price = {1}, .match = 1, .shares = 1, .locate = 13,
                               .tracking = 0, .side = itch::Side::buy, .stock = aapl};
    for (std::vector<std::byte> message : {bytes_of(sell), bytes_of(not_read)}) {
        ReplayRig rig;
        message.pop_back();
        rig.push(day_slot(message));
        EXPECT_DEATH(rig.play(), "a day message has the wrong length");
    }
    EXPECT_DEATH(static_cast<void>(day_slot(std::vector<std::byte>(51))), "1 to 50 bytes");
    EXPECT_DEATH(static_cast<void>(day_slot({})), "1 to 50 bytes");
}

// Plays a whole day file and gives the number of the first message that comes back different
std::optional<std::uint64_t> first_difference(std::span<const std::byte> file, std::size_t limit) {
    // Far less room than messages, so most of them go through the outbox
    ReplayRig rig(ReplayRig::Room{.day = 128, .published = 8});
    const auto reader = std::make_unique<messages::DayReader>();
    reader->give(file);
    std::vector<DaySlot> given;
    std::uint64_t checked = 0;
    bool ended = false;
    for (;;) {
        while (!ended && rig.day.has_room(1)) {
            const auto message = reader->next();
            ended = !message;
            const DaySlot slot = message ? day_slot(*message) : DaySlot{};
            EXPECT_TRUE(rig.day.push(slot));
            if (message) {
                given.push_back(slot);
            }
        }
        const std::size_t played = rig.play(0, limit);
        do {
            while (const PublishedSlot* slot = rig.ring.front()) {
                if (checked == given.size() ||
                    !std::ranges::equal(slot->bytes(), given[checked].bytes())) {
                    return checked;
                }
                rig.ring.pop();
                ++checked;
            }
        } while (!rig.outbox.empty_into_rings() || rig.ring.front() != nullptr);
        if (played == 0) {
            break;
        }
    }
    return checked == given.size() ? std::nullopt : std::optional(checked);
}

TEST(Replayer, GeneratedDaysComeBackUnchanged) {
    for (std::uint64_t seed = 1; seed <= 200; ++seed) {
        ASSERT_EQ(first_difference(generated_day(seed, {}), 1 + seed % 64), std::nullopt)
            << "seed " << seed;
    }
}

}  // namespace
}  // namespace darkstar::venue
