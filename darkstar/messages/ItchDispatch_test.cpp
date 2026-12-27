#include "darkstar/messages/Codec_test.h"
#include "darkstar/messages/Itch.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace darkstar::messages::itch {
namespace {

using namespace codec_test;

// The day's first Add Order and Order Delete
constexpr std::array<unsigned char, 36> first_add_order{
    0x41, 0x20, 0xF0, 0x00, 0x00, 0x0D, 0x18, 0xC2, 0xEE, 0x38, 0xB2, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x08, 0x42, 0x00, 0x00, 0x05, 0xDC,
    0x56, 0x4F, 0x44, 0x20, 0x20, 0x20, 0x20, 0x20, 0x00, 0x03, 0x07, 0x00};

constexpr std::array<unsigned char, 19> first_order_delete{
    0x44, 0x1D, 0x21, 0x00, 0x00, 0x0D, 0x18, 0xC4, 0x68, 0x88,
    0x95, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05, 0xF4};

TEST(ItchView, TypeAndLocate) {
    const auto add = from(first_add_order);
    const ItchView view(add);
    EXPECT_EQ(view.type(), ItchType::add_order);
    EXPECT_EQ(view.locate(), 8'432);
    const ItchView empty(std::span<const std::byte>{});
    EXPECT_FALSE(empty.type().has_value());
    EXPECT_FALSE(empty.locate().has_value());
    const ItchView two(std::span(add).first(2));
    EXPECT_EQ(two.type(), ItchType::add_order);
    EXPECT_FALSE(two.locate().has_value());
    EXPECT_EQ(ItchView(std::span(add).first(3)).locate(), 8'432);
}

struct AddsOnly {
    std::vector<AddOrder> adds;
    void on(const AddOrder& add) { adds.push_back(add); }
};

TEST(ItchDispatch, CallsOnlyHandledTypes) {
    AddsOnly handler;
    EXPECT_EQ(dispatch_itch(from(first_add_order), handler), Dispatch::handled);
    ASSERT_EQ(handler.adds.size(), 1U);
    EXPECT_EQ(handler.adds[0].ref, 8U);
    const auto deleted = from(first_order_delete);
    EXPECT_EQ(dispatch_itch(deleted, handler), Dispatch::unhandled);
    // A decoder would refuse a short Delete so unhandled here shows none was called
    EXPECT_EQ(dispatch_itch(std::span(deleted).first(18), handler), Dispatch::unhandled);
    EXPECT_EQ(handler.adds.size(), 1U);
}

struct ByValue {
    void on(AddOrder) {}
};
struct ConstOn {
    void on(const AddOrder&) const {}
};
struct Generic {
    template <class Message>
    void on(const Message&) {}
};
struct ReturnsCount {
    int seen = 0;
    [[nodiscard]] int on(const AddOrder&) { return ++seen; }
};
struct ByMutableReference {
    void on(AddOrder&) {}
};
struct ByRvalue {
    void on(AddOrder&&) {}
};

// Each shape an on may take, and the ones that would otherwise skip every message without a word
static_assert(Handles<AddsOnly, AddOrder> && Handles<ByValue, AddOrder> &&
              Handles<const ConstOn, AddOrder> && Handles<Generic, OrderDelete> &&
              Handles<ReturnsCount, AddOrder>);
static_assert(!Handles<AddsOnly, OrderDelete> && !HandlesWrongly<AddsOnly, OrderDelete>);
static_assert(HandlesWrongly<ByMutableReference, AddOrder> && HandlesWrongly<ByRvalue, AddOrder> &&
              HandlesWrongly<const AddsOnly, AddOrder>);

TEST(ItchDispatch, AcceptsConstHandlersAndOnsThatReturn) {
    const auto add = from(first_add_order);
    const ConstOn constant;
    EXPECT_EQ(dispatch_itch(add, constant), Dispatch::handled);
    ReturnsCount counting;
    EXPECT_EQ(dispatch_itch(add, counting), Dispatch::handled);
    EXPECT_EQ(counting.seen, 1);
}

TEST(ItchDispatch, UnknownType) {
    AddsOnly handler;
    const std::array<std::byte, 1> z{std::byte{'Z'}};
    EXPECT_EQ(dispatch_itch(z, handler), Dispatch::unknown_type);
    auto lower = from(first_add_order);
    lower[0] = std::byte{'a'};
    EXPECT_EQ(dispatch_itch(lower, handler), Dispatch::unknown_type);
    EXPECT_TRUE(handler.adds.empty());
}

TEST(ItchDispatch, EmptyMessageIsBadSize) {
    AddsOnly handler;
    EXPECT_EQ(dispatch_itch(std::span<const std::byte>{}, handler), Dispatch::bad_size);
    const auto add = from(first_add_order);
    EXPECT_EQ(dispatch_itch(std::span(add).first(35), handler), Dispatch::bad_size);
    EXPECT_TRUE(handler.adds.empty());
}

// Counts the calls of each struct's on by its type byte
struct EveryType {
    std::array<int, 256> calls{};
    template <class Message>
    void on(const Message&) {
        ++calls[static_cast<unsigned char>(Message::type)];
    }
};

struct Nothing {};

// A case that called another type's decoder would see the wrong type byte and give bad_size
template <class... Message>
void dispatch_one_of_each() {
    EveryType every;
    Nothing nothing;
    const auto check = [&](const auto& message) {
        const auto bytes = encoded(message);
        const auto type = static_cast<unsigned char>(message.type);
        EXPECT_EQ(dispatch_itch(bytes, every), Dispatch::handled) << type;
        EXPECT_EQ(every.calls[type], 1) << type;
        EXPECT_EQ(dispatch_itch(bytes, nothing), Dispatch::unhandled) << type;
    };
    (check(Message{}), ...);
    int total = 0;
    for (const int n : every.calls) {
        total += n;
    }
    EXPECT_EQ(total, static_cast<int>(sizeof...(Message)));
}

TEST(ItchDispatch, EveryTypeReachesItsOwnOn) {
    dispatch_one_of_each<SystemEvent, StockDirectory, StockTradingAction, RegShoRestriction,
                         MarketParticipantPosition, MwcbDeclineLevel, MwcbStatus,
                         IpoQuotingPeriodUpdate, LuldAuctionCollar, OperationalHalt, AddOrder,
                         AddOrderMpid, OrderExecuted, OrderExecutedWithPrice, OrderCancel,
                         OrderDelete, OrderReplace, Trade, CrossTrade, BrokenTrade,
                         NetOrderImbalance, RetailPriceImprovement,
                         DirectListingPriceDiscovery>();
}

}  // namespace
}  // namespace darkstar::messages::itch
