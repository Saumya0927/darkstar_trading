#include "darkstar/messages/Itch.h"
#include "darkstar/messages/TestPrint.h"
#include "darkstar/messages/Text.h"

#include "darkstar/testkit/Property.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>

// Generic code outside the protocol's namespace finds render through the argument's type
template <class T>
std::size_t render_by_lookup(const T& value, std::span<char> out) {
    return render(value, out);
}

namespace darkstar::messages::itch {
namespace {

template <class... T>
constexpr bool plain = ((std::is_trivially_copyable_v<T> && std::is_standard_layout_v<T>) && ...);
static_assert(plain<AddOrder, AddOrderMpid, OrderExecuted, OrderExecutedWithPrice, OrderCancel,
                    OrderDelete, OrderReplace, Trade, CrossTrade, BrokenTrade>);

template <std::size_t N>
std::array<std::byte, N> from(const std::array<unsigned char, N>& raw) {
    std::array<std::byte, N> out{};
    for (std::size_t i = 0; i < N; ++i) {
        out[i] = std::byte{raw[i]};
    }
    return out;
}

template <class T>
std::string rendered(const T& value) {
    std::array<char, 512> line{};
    return std::string(line.data(), render(value, line));
}

template <class T>
std::array<std::byte, T::bytes> encoded(const T& value) {
    std::array<std::byte, T::bytes> out{};
    encode(value, out);
    return out;
}

// One byte short, one long, empty, or with a byte that is no ITCH type, a decoder returns nothing
template <std::size_t N, class Decode>
void expect_rejects(const std::array<std::byte, N>& message, Decode decode) {
    EXPECT_FALSE(decode(std::span(message).first(N - 1)).has_value());
    std::array<std::byte, N + 1> longer{};
    std::ranges::copy(message, longer.begin());
    EXPECT_FALSE(decode(longer).has_value());
    EXPECT_FALSE(decode(std::span<const std::byte>{}).has_value());
    auto no_type = message;
    no_type[0] = std::byte{'Z'};
    EXPECT_FALSE(decode(no_type).has_value());
}

template <class T, class Decode>
bool round_trips(const T& value, Decode decode) {
    return decode(encoded(value)) == value;
}

// Draws cover each field's whole wire range, and codes and text take any byte
std::uint16_t u16(testkit::Source& s) { return static_cast<std::uint16_t>(s.draw(1U << 16)); }
std::uint32_t u32(testkit::Source& s) { return static_cast<std::uint32_t>(s.draw(1ULL << 32)); }
std::uint64_t u64(testkit::Source& s) { return s.draw(0); }
DayNanos time48(testkit::Source& s) { return DayNanos{s.draw(1ULL << 48)}; }
Price price4(testkit::Source& s) { return Price{static_cast<std::int64_t>(s.draw(1ULL << 32))}; }

template <class E>
E code(testkit::Source& s) {
    return static_cast<E>(static_cast<char>(s.draw(256)));
}

template <std::size_t N>
std::array<char, N> text(testkit::Source& s) {
    std::array<char, N> out{};
    for (char& c : out) {
        c = static_cast<char>(s.draw(256));
    }
    return out;
}

// The first message of each type on the replayed day, and B built from its table

constexpr std::array<unsigned char, 36> first_add_order{
    0x41, 0x20, 0xF0, 0x00, 0x00, 0x0D, 0x18, 0xC2, 0xEE, 0x38, 0xB2, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x08, 0x42, 0x00, 0x00, 0x05, 0xDC,
    0x56, 0x4F, 0x44, 0x20, 0x20, 0x20, 0x20, 0x20, 0x00, 0x03, 0x07, 0x00};

constexpr std::array<unsigned char, 40> first_add_order_mpid{
    0x46, 0x22, 0xCC, 0x00, 0x00, 0x0D, 0x18, 0xC4, 0xC4, 0xC4, 0x66, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x23, 0x5C, 0x53, 0x00, 0x00, 0x00, 0x64, 0x5A, 0x56, 0x5A, 0x5A,
    0x54, 0x20, 0x20, 0x20, 0x00, 0xE9, 0x75, 0xA0, 0x4C, 0x45, 0x48, 0x4D};

constexpr std::array<unsigned char, 31> first_order_executed{
    0x45, 0x0A, 0xB5, 0x00, 0x02, 0x0D, 0x18, 0xC3, 0xB0, 0x4D, 0xAF, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x09, 0xC6, 0x00, 0x00, 0x00, 0x64, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x45, 0x94};

constexpr std::array<unsigned char, 36> first_order_executed_with_price{
    0x43, 0x1D, 0x21, 0x00, 0x01, 0x1A, 0xC4, 0x7A, 0x67, 0x69, 0xFA, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x8E, 0x26, 0x20, 0x00, 0x00, 0x01, 0x79, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0xBE, 0x89, 0x4E, 0x00, 0x31, 0x6C, 0x58};

constexpr std::array<unsigned char, 23> first_order_cancel{
    0x58, 0x1E, 0x52, 0x00, 0x00, 0x0D, 0x18, 0xC5, 0x96, 0x68, 0xE7, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x13, 0x60, 0x00, 0x00, 0x00, 0xC8};

constexpr std::array<unsigned char, 19> first_order_delete{
    0x44, 0x1D, 0x21, 0x00, 0x00, 0x0D, 0x18, 0xC4, 0x68, 0x88,
    0x95, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05, 0xF4};

constexpr std::array<unsigned char, 35> first_order_replace{
    0x55, 0x03, 0xE4, 0x00, 0x00, 0x0D, 0x18, 0xC4, 0x71, 0x61, 0xBA, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x28, 0x81, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x45, 0x29, 0x00, 0x00, 0x01, 0xF4, 0x00, 0x05, 0x8F, 0xD4};

constexpr std::array<unsigned char, 44> first_trade{
    0x50, 0x12, 0xBD, 0x00, 0x02, 0x0D, 0x19, 0xC4, 0xF3, 0x6F, 0x5D, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x42, 0x00, 0x00, 0x00, 0x32, 0x4C, 0x49, 0x4E, 0x20, 0x20, 0x20,
    0x20, 0x20, 0x00, 0x1F, 0x8F, 0x4C, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x45, 0xAD};

constexpr std::array<unsigned char, 40> first_cross_trade{
    0x51, 0x17, 0x36, 0x00, 0x01, 0x1F, 0x1A, 0xCE, 0xE8, 0xE6, 0xD7, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x3E, 0x4F, 0x56, 0x42, 0x43, 0x20, 0x20, 0x20, 0x20, 0x00,
    0x05, 0x27, 0x88, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x8D, 0x7D, 0x4F};

constexpr std::array<unsigned char, 19> built_broken_trade{
    0x42, 0x00, 0x01, 0x00, 0x02, 0x1F, 0x1A, 0xCE, 0xE8, 0xE6,
    0xD7, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x8D, 0x7D};

// Order 8 buys 1,500 VOD at $19.84, 768 microseconds after 4 am
constexpr AddOrder vod_buy{
    .time = DayNanos{14'400'000'768'178},
    .ref = 8,
    .price = Price{198'400},
    .shares = 1'500,
    .locate = 8'432,
    .tracking = 0,
    .side = Side::buy,
    .stock = {'V', 'O', 'D', ' ', ' ', ' ', ' ', ' '},
};

TEST(ItchBook, AddOrderRealBytes) {
    EXPECT_EQ(decode_add_order(from(first_add_order)), vod_buy);
    EXPECT_EQ(encoded(vod_buy), from(first_add_order));
}

testkit::Gen<AddOrder> any_add_order() {
    return {[](testkit::Source& s) {
        return AddOrder{.time = time48(s),
                        .ref = u64(s),
                        .price = price4(s),
                        .shares = u32(s),
                        .locate = u16(s),
                        .tracking = u16(s),
                        .side = code<Side>(s),
                        .stock = text<8>(s)};
    }};
}

DARKSTAR_PROPERTY(ItchBook, AddOrderRoundTrips, any_add_order(), [](const AddOrder& v) {
    return round_trips(v, decode_add_order);
})

TEST(ItchBook, AddOrderRejectsWrongSize) {
    expect_rejects(from(first_add_order), decode_add_order);
}

TEST(ItchBook, AddOrderRenders) {
    EXPECT_EQ(rendered(vod_buy),
              "AddOrder locate=8432 tracking=0 time=14400000768178 ref=8 side=B shares=1500 "
              "stock=\"VOD     \" price=198400");
    std::array<char, 20> short_line{};
    EXPECT_EQ(render(vod_buy, short_line), 0U);
}

constexpr AddOrderMpid lehm_sell{
    .time = DayNanos{14'400'031'605'862},
    .ref = 9'052,
    .price = Price{15'300'000},
    .shares = 100,
    .locate = 8'908,
    .tracking = 0,
    .side = Side::sell,
    .stock = {'Z', 'V', 'Z', 'Z', 'T', ' ', ' ', ' '},
    .attribution = {'L', 'E', 'H', 'M'},
};

TEST(ItchBook, AddOrderMpidRealBytes) {
    EXPECT_EQ(decode_add_order_mpid(from(first_add_order_mpid)), lehm_sell);
    EXPECT_EQ(encoded(lehm_sell), from(first_add_order_mpid));
}

testkit::Gen<AddOrderMpid> any_add_order_mpid() {
    return {[](testkit::Source& s) {
        return AddOrderMpid{.time = time48(s),
                            .ref = u64(s),
                            .price = price4(s),
                            .shares = u32(s),
                            .locate = u16(s),
                            .tracking = u16(s),
                            .side = code<Side>(s),
                            .stock = text<8>(s),
                            .attribution = text<4>(s)};
    }};
}

DARKSTAR_PROPERTY(ItchBook, AddOrderMpidRoundTrips, any_add_order_mpid(),
                  [](const AddOrderMpid& v) {
    return round_trips(v, decode_add_order_mpid);
})

TEST(ItchBook, AddOrderMpidRejectsWrongSize) {
    expect_rejects(from(first_add_order_mpid), decode_add_order_mpid);
}

TEST(ItchBook, AddOrderMpidRenders) {
    EXPECT_EQ(rendered(lehm_sell),
              "AddOrderMpid locate=8908 tracking=0 time=14400031605862 ref=9052 side=S shares=100 "
              "stock=\"ZVZZT   \" price=15300000 attribution=\"LEHM\"");
}

constexpr OrderExecuted first_execution{
    .time = DayNanos{14'400'013'487'535},
    .ref = 2'502,
    .match = 17'812,
    .executed_shares = 100,
    .locate = 2'741,
    .tracking = 2,
};

TEST(ItchBook, OrderExecutedRealBytes) {
    EXPECT_EQ(decode_order_executed(from(first_order_executed)), first_execution);
    EXPECT_EQ(encoded(first_execution), from(first_order_executed));
}

testkit::Gen<OrderExecuted> any_order_executed() {
    return {[](testkit::Source& s) {
        return OrderExecuted{.time = time48(s),
                             .ref = u64(s),
                             .match = u64(s),
                             .executed_shares = u32(s),
                             .locate = u16(s),
                             .tracking = u16(s)};
    }};
}

DARKSTAR_PROPERTY(ItchBook, OrderExecutedRoundTrips, any_order_executed(),
                  [](const OrderExecuted& v) {
    return round_trips(v, decode_order_executed);
})

TEST(ItchBook, OrderExecutedRejectsWrongSize) {
    expect_rejects(from(first_order_executed), decode_order_executed);
}

TEST(ItchBook, OrderExecutedRenders) {
    EXPECT_EQ(rendered(first_execution),
              "OrderExecuted locate=2741 tracking=2 time=14400013487535 ref=2502 "
              "executed_shares=100 match=17812");
}

constexpr OrderExecutedWithPrice first_priced_execution{
    .time = DayNanos{29'431'169'509'882},
    .ref = 9'315'872,
    .match = 48'777,
    .execution_price = Price{3'239'000},
    .executed_shares = 377,
    .locate = 7'457,
    .tracking = 1,
    .printable = Printable::no,
};

TEST(ItchBook, OrderExecutedWithPriceRealBytes) {
    EXPECT_EQ(decode_order_executed_with_price(from(first_order_executed_with_price)),
              first_priced_execution);
    EXPECT_EQ(encoded(first_priced_execution), from(first_order_executed_with_price));
}

testkit::Gen<OrderExecutedWithPrice> any_order_executed_with_price() {
    return {[](testkit::Source& s) {
        return OrderExecutedWithPrice{.time = time48(s),
                                      .ref = u64(s),
                                      .match = u64(s),
                                      .execution_price = price4(s),
                                      .executed_shares = u32(s),
                                      .locate = u16(s),
                                      .tracking = u16(s),
                                      .printable = code<Printable>(s)};
    }};
}

DARKSTAR_PROPERTY(ItchBook, OrderExecutedWithPriceRoundTrips, any_order_executed_with_price(),
                  [](const OrderExecutedWithPrice& v) {
    return round_trips(v, decode_order_executed_with_price);
})

TEST(ItchBook, OrderExecutedWithPriceRejectsWrongSize) {
    expect_rejects(from(first_order_executed_with_price), decode_order_executed_with_price);
}

TEST(ItchBook, OrderExecutedWithPriceRenders) {
    EXPECT_EQ(rendered(first_priced_execution),
              "OrderExecutedWithPrice locate=7457 tracking=1 time=29431169509882 ref=9315872 "
              "executed_shares=377 match=48777 printable=N execution_price=3239000");
}

constexpr OrderCancel first_cancel{
    .time = DayNanos{14'400'045'344'999},
    .ref = 4'960,
    .cancelled_shares = 200,
    .locate = 7'762,
    .tracking = 0,
};

TEST(ItchBook, OrderCancelRealBytes) {
    EXPECT_EQ(decode_order_cancel(from(first_order_cancel)), first_cancel);
    EXPECT_EQ(encoded(first_cancel), from(first_order_cancel));
}

testkit::Gen<OrderCancel> any_order_cancel() {
    return {[](testkit::Source& s) {
        return OrderCancel{.time = time48(s),
                           .ref = u64(s),
                           .cancelled_shares = u32(s),
                           .locate = u16(s),
                           .tracking = u16(s)};
    }};
}

DARKSTAR_PROPERTY(ItchBook, OrderCancelRoundTrips, any_order_cancel(), [](const OrderCancel& v) {
    return round_trips(v, decode_order_cancel);
})

TEST(ItchBook, OrderCancelRejectsWrongSize) {
    expect_rejects(from(first_order_cancel), decode_order_cancel);
}

TEST(ItchBook, OrderCancelRenders) {
    EXPECT_EQ(rendered(first_cancel),
              "OrderCancel locate=7762 tracking=0 time=14400045344999 ref=4960 "
              "cancelled_shares=200");
}

constexpr OrderDelete first_delete{
    .time = DayNanos{14'400'025'561'237},
    .ref = 1'524,
    .locate = 7'457,
    .tracking = 0,
};

TEST(ItchBook, OrderDeleteRealBytes) {
    EXPECT_EQ(decode_order_delete(from(first_order_delete)), first_delete);
    EXPECT_EQ(encoded(first_delete), from(first_order_delete));
}

testkit::Gen<OrderDelete> any_order_delete() {
    return {[](testkit::Source& s) {
        return OrderDelete{
            .time = time48(s), .ref = u64(s), .locate = u16(s), .tracking = u16(s)};
    }};
}

DARKSTAR_PROPERTY(ItchBook, OrderDeleteRoundTrips, any_order_delete(), [](const OrderDelete& v) {
    return round_trips(v, decode_order_delete);
})

TEST(ItchBook, OrderDeleteRejectsWrongSize) {
    expect_rejects(from(first_order_delete), decode_order_delete);
}

TEST(ItchBook, OrderDeleteRenders) {
    EXPECT_EQ(rendered(first_delete),
              "OrderDelete locate=7457 tracking=0 time=14400025561237 ref=1524");
}

constexpr OrderReplace first_replace{
    .time = DayNanos{14'400'026'141'114},
    .old_ref = 10'369,
    .new_ref = 17'705,
    .price = Price{364'500},
    .shares = 500,
    .locate = 996,
    .tracking = 0,
};

TEST(ItchBook, OrderReplaceRealBytes) {
    EXPECT_EQ(decode_order_replace(from(first_order_replace)), first_replace);
    EXPECT_EQ(encoded(first_replace), from(first_order_replace));
}

testkit::Gen<OrderReplace> any_order_replace() {
    return {[](testkit::Source& s) {
        return OrderReplace{.time = time48(s),
                            .old_ref = u64(s),
                            .new_ref = u64(s),
                            .price = price4(s),
                            .shares = u32(s),
                            .locate = u16(s),
                            .tracking = u16(s)};
    }};
}

DARKSTAR_PROPERTY(ItchBook, OrderReplaceRoundTrips, any_order_replace(), [](const OrderReplace& v) {
    return round_trips(v, decode_order_replace);
})

TEST(ItchBook, OrderReplaceRejectsWrongSize) {
    expect_rejects(from(first_order_replace), decode_order_replace);
}

TEST(ItchBook, OrderReplaceRenders) {
    EXPECT_EQ(rendered(first_replace),
              "OrderReplace locate=996 tracking=0 time=14400026141114 old_ref=10369 new_ref=17705 "
              "shares=500 price=364500");
}

constexpr Trade first_trade_value{
    .time = DayNanos{14'404'329'631'581},
    .ref = 0,
    .price = Price{2'068'300},
    .match = 17'837,
    .shares = 50,
    .locate = 4'797,
    .tracking = 2,
    .side = Side::buy,
    .stock = {'L', 'I', 'N', ' ', ' ', ' ', ' ', ' '},
};

TEST(ItchBook, TradeRealBytes) {
    EXPECT_EQ(decode_trade(from(first_trade)), first_trade_value);
    EXPECT_EQ(encoded(first_trade_value), from(first_trade));
}

testkit::Gen<Trade> any_trade() {
    return {[](testkit::Source& s) {
        return Trade{.time = time48(s),
                     .ref = u64(s),
                     .price = price4(s),
                     .match = u64(s),
                     .shares = u32(s),
                     .locate = u16(s),
                     .tracking = u16(s),
                     .side = code<Side>(s),
                     .stock = text<8>(s)};
    }};
}

DARKSTAR_PROPERTY(ItchBook, TradeRoundTrips, any_trade(), [](const Trade& v) {
    return round_trips(v, decode_trade);
})

TEST(ItchBook, TradeRejectsWrongSize) {
    expect_rejects(from(first_trade), decode_trade);
}

TEST(ItchBook, TradeRenders) {
    EXPECT_EQ(rendered(first_trade_value),
              "Trade locate=4797 tracking=2 time=14404329631581 ref=0 side=B shares=50 "
              "stock=\"LIN     \" price=2068300 match=17837");
}

// The opening cross in OVBC, 981 microseconds after 9:30
constexpr CrossTrade opening_cross{
    .time = DayNanos{34'200'000'980'695},
    .shares = 62,
    .cross_price = Price{337'800},
    .match = 101'757,
    .locate = 5'942,
    .tracking = 1,
    .stock = {'O', 'V', 'B', 'C', ' ', ' ', ' ', ' '},
    .cross_type = CrossType::opening,
};

TEST(ItchBook, CrossTradeRealBytes) {
    EXPECT_EQ(decode_cross_trade(from(first_cross_trade)), opening_cross);
    EXPECT_EQ(encoded(opening_cross), from(first_cross_trade));
}

testkit::Gen<CrossTrade> any_cross_trade() {
    return {[](testkit::Source& s) {
        return CrossTrade{.time = time48(s),
                          .shares = u64(s),
                          .cross_price = price4(s),
                          .match = u64(s),
                          .locate = u16(s),
                          .tracking = u16(s),
                          .stock = text<8>(s),
                          .cross_type = code<CrossType>(s)};
    }};
}

DARKSTAR_PROPERTY(ItchBook, CrossTradeRoundTrips, any_cross_trade(), [](const CrossTrade& v) {
    return round_trips(v, decode_cross_trade);
})

TEST(ItchBook, CrossTradeRejectsWrongSize) {
    expect_rejects(from(first_cross_trade), decode_cross_trade);
}

TEST(ItchBook, CrossTradeRenders) {
    EXPECT_EQ(rendered(opening_cross),
              "CrossTrade locate=5942 tracking=1 time=34200000980695 shares=62 stock=\"OVBC    \" "
              "cross_price=337800 match=101757 cross_type=O");
}

// Broken Trade, which the day has none of

constexpr BrokenTrade broken_cross{
    .time = DayNanos{34'200'000'980'695},
    .match = 101'757,
    .locate = 1,
    .tracking = 2,
};

TEST(ItchBook, BrokenTradeFromTheTable) {
    EXPECT_EQ(decode_broken_trade(from(built_broken_trade)), broken_cross);
    EXPECT_EQ(encoded(broken_cross), from(built_broken_trade));
}

testkit::Gen<BrokenTrade> any_broken_trade() {
    return {[](testkit::Source& s) {
        return BrokenTrade{
            .time = time48(s), .match = u64(s), .locate = u16(s), .tracking = u16(s)};
    }};
}

DARKSTAR_PROPERTY(ItchBook, BrokenTradeRoundTrips, any_broken_trade(), [](const BrokenTrade& v) {
    return round_trips(v, decode_broken_trade);
})

TEST(ItchBook, BrokenTradeRejectsWrongSize) {
    expect_rejects(from(built_broken_trade), decode_broken_trade);
}

TEST(ItchBook, BrokenTradeRenders) {
    EXPECT_EQ(rendered(broken_cross),
              "BrokenTrade locate=1 tracking=2 time=34200000980695 match=101757");
}

// Every byte value is read through Code because the lint rejects casting a constant to an enum
template <class E>
std::string defined_bytes() {
    std::string defined;
    for (unsigned value = 0; value < 256; ++value) {
        const std::array<std::byte, 1> byte{std::byte{static_cast<unsigned char>(value)}};
        if (is_defined(read(byte, Code<E, 0>{}))) {
            defined += static_cast<char>(value);
        }
    }
    return defined;
}

TEST(ItchBook, CodesDefineExactlyTheSpecificationsValues) {
    EXPECT_EQ(defined_bytes<ItchType>(), "ABCDEFHIJKLNOPQRSUVWXYh");
    EXPECT_EQ(defined_bytes<Side>(), "BS");
    EXPECT_EQ(defined_bytes<Printable>(), "NY");
    EXPECT_EQ(defined_bytes<CrossType>(), "CHO");
}

TEST(ItchBook, EachStructKnowsItsTypeAndLength) {
    EXPECT_EQ(encoded(vod_buy)[0], std::byte{'A'});
    static_assert(AddOrder::type == ItchType::add_order && AddOrder::bytes == 36);
    static_assert(AddOrderMpid::type == ItchType::add_order_mpid && AddOrderMpid::bytes == 40);
    static_assert(OrderExecuted::type == ItchType::order_executed && OrderExecuted::bytes == 31);
    static_assert(OrderExecutedWithPrice::type == ItchType::order_executed_with_price &&
                  OrderExecutedWithPrice::bytes == 36);
    static_assert(OrderCancel::type == ItchType::order_cancel && OrderCancel::bytes == 23);
    static_assert(OrderDelete::type == ItchType::order_delete && OrderDelete::bytes == 19);
    static_assert(OrderReplace::type == ItchType::order_replace && OrderReplace::bytes == 35);
    static_assert(Trade::type == ItchType::trade && Trade::bytes == 44);
    static_assert(CrossTrade::type == ItchType::cross_trade && CrossTrade::bytes == 40);
    static_assert(BrokenTrade::type == ItchType::broken_trade && BrokenTrade::bytes == 19);
}

// Any shorter buffer gives 0 so a caller never keeps half a line
TEST(ItchBook, RenderNeedsTheWholeLine) {
    std::array<char, 512> line{};
    const auto check = [&line](const auto& value) {
        const std::size_t full = render(value, line);
        ASSERT_GT(full, 0U);
        for (std::size_t n = 0; n < full; ++n) {
            EXPECT_EQ(render(value, std::span(line).first(n)), 0U) << n;
        }
        EXPECT_EQ(render(value, std::span(line).first(full)), full);
    };
    check(vod_buy);
    check(lehm_sell);
}

// A newline, quote or backslash inside a field would break the one line and its quoting
TEST(ItchBook, RenderEscapesBytesOutsidePrintableText) {
    auto m = from(first_add_order);
    m[19] = std::byte{'\n'};
    const std::array<unsigned char, 8> odd_stock{'A', '"', 'B', 0x00, '\n', 'C', '\\', 0x7F};
    for (std::size_t i = 0; i < odd_stock.size(); ++i) {
        m[24 + i] = std::byte{odd_stock[i]};
    }
    const AddOrder odd = decode_add_order(m).value_or(AddOrder{});
    EXPECT_EQ(rendered(odd),
              "AddOrder locate=8432 tracking=0 time=14400000768178 ref=8 side=\\x0A shares=1500 "
              "stock=\"A\\x22B\\x00\\x0AC\\x5C\\x7F\" price=198400");
    auto executed = from(first_order_executed_with_price);
    executed[31] = std::byte{' '};
    const OrderExecutedWithPrice spaced =
        decode_order_executed_with_price(executed).value_or(OrderExecutedWithPrice{});
    EXPECT_NE(rendered(spaced).find(" printable=\\x20 "), std::string::npos);
}

TEST(ItchBook, RenderIsFoundThroughTheStructsNamespace) {
    std::array<char, 512> line{};
    EXPECT_EQ(std::string_view(line.data(), render_by_lookup(vod_buy, line)), rendered(vod_buy));
}

}  // namespace
}  // namespace darkstar::messages::itch
