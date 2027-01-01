#include "darkstar/messages/Ouch.h"
#include "darkstar/messages/Codec_test.h"
#include "darkstar/messages/Text.h"

#include "darkstar/testkit/Generators.h"
#include "darkstar/testkit/Property.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace darkstar::messages::ouch {
namespace {

using namespace codec_test;

using Bytes = std::vector<std::byte>;

constexpr ClOrdId epoch7_thread1{'0', '0', '0', '0', '0', '0', '0', '7', '0', '1', ' ', ' ', ' ',
                                 ' '};

const EnterOrder buy_aapl{
    .price = Price{3'100'500},
    .user_ref_num = 31,
    .quantity = 100,
    .options = {},
    .side = Side::buy,
    .symbol = {'A', 'A', 'P', 'L', ' ', ' ', ' ', ' '},
    .time_in_force = TimeInForce::day,
    .display = Display::visible,
    .capacity = Capacity::principal,
    .intermarket_sweep_eligibility = YesNo::no,
    .cross_type = CrossType::continuous,
    .cl_ord_id = epoch7_thread1,
};

// Calls check with each message type that can carry options, its decoder, and if it always has an
// appendage length
template <class Check>
void for_each_with_options(Check check) {
    check(buy_aapl, decode_enter_order, true);
    check(ReplaceOrderRequest{}, decode_replace_order_request, true);
    check(CancelOrderRequest{}, decode_cancel_order_request, false);
    check(AccountQueryRequest{}, decode_account_query_request, false);
    check(OrderAccepted{}, decode_order_accepted, true);
    check(OrderReplaced{}, decode_order_replaced, true);
    check(OrderCanceled{}, decode_order_canceled, false);
    check(OrderExecuted{}, decode_order_executed, true);
    check(Rejected{}, decode_rejected, false);
    check(CancelReject{}, decode_cancel_reject, false);
    check(AccountQueryResponse{}, decode_account_query_response, false);
}

// The message's own fields, then an appendage length and the appendage
template <class Message>
Bytes with_appendage(const Message& message, bool always, std::size_t length,
                     const Bytes& appendage) {
    const auto plain_bytes = encoded(message);
    Bytes out(plain_bytes.begin(), plain_bytes.end() - (always ? 2 : 0));
    out.push_back(std::byte{static_cast<unsigned char>(length >> 8)});
    out.push_back(std::byte{static_cast<unsigned char>(length)});
    out.insert(out.end(), appendage.begin(), appendage.end());
    return out;
}

template <std::size_t N>
Bytes bytes_of(const std::array<unsigned char, N>& raw) {
    const auto bytes = from(raw);
    return {bytes.begin(), bytes.end()};
}

// A minimum quantity of 100, post only, and a user reference index
const Bytes three_options = bytes_of<12>({5, 3, 0, 0, 0, 100, 2, 12, 'P', 2, 28, 1});

TEST(Ouch, DefinedCodes) {
    EXPECT_EQ(defined_bytes<FromClient>(), "OQUX");
    EXPECT_EQ(defined_bytes<FromVenue>(), "ACEIJQSU");
    EXPECT_EQ(defined_bytes<Side>(), "BEST");
    EXPECT_EQ(defined_bytes<TimeInForce>(), "0356E");
    EXPECT_EQ(defined_bytes<Display>(), "ANYZ");
    EXPECT_EQ(defined_bytes<Capacity>(), "AOPR");
    EXPECT_EQ(defined_bytes<CrossType>(), "ACEHNORS");
    EXPECT_EQ(defined_bytes<OrderState>(), "DL");
    EXPECT_EQ(defined_bytes<EventCode>(), "ES");
    EXPECT_EQ(defined_bytes<CancelReason>(), "DEFGHIKQSTUXZe");
    EXPECT_EQ(defined_bytes<LiquidityFlag>(), "01235789ACHJKLMNOReijkmnpqrtu");
    for (unsigned value = 0; value <= 0xFFFF; ++value) {
        std::array<std::byte, 2> bytes{};
        write(bytes, BigEndian<std::uint16_t, 0>{}, static_cast<std::uint16_t>(value));
        const bool listed = (value >= 0x01 && value <= 0x33) || value == 0x40;
        EXPECT_EQ(is_defined(read(bytes, Code<RejectReason, 0>{})), listed) << value;
    }
}

template <class... E>
std::string letters(E... values) {
    return {std::to_underlying(values)...};
}

// Each name beside the letter the specification gives it
TEST(Ouch, NamesMeanTheirLetters) {
    EXPECT_EQ(letters(FromClient::enter_order, FromClient::replace_order_request,
                      FromClient::cancel_order_request, FromClient::account_query_request), "OUXQ");
    EXPECT_EQ(letters(FromVenue::system_event, FromVenue::order_accepted, FromVenue::order_replaced,
                      FromVenue::order_canceled, FromVenue::order_executed, FromVenue::rejected,
                      FromVenue::cancel_reject, FromVenue::account_query_response), "SAUCEJIQ");
    EXPECT_EQ(letters(Side::buy, Side::sell, Side::sell_short, Side::sell_short_exempt), "BSTE");
    EXPECT_EQ(letters(TimeInForce::day, TimeInForce::immediate_or_cancel,
                      TimeInForce::extended_hours, TimeInForce::until_expire_time,
                      TimeInForce::after_hours), "0356E");
    EXPECT_EQ(letters(Display::visible, Display::hidden, Display::attributable,
                      Display::conformant), "YNAZ");
    EXPECT_EQ(letters(Capacity::agency, Capacity::principal, Capacity::riskless, Capacity::other),
              "APRO");
    EXPECT_EQ(letters(CrossType::continuous, CrossType::opening, CrossType::closing,
                      CrossType::halted_or_ipo, CrossType::supplemental, CrossType::retail,
                      CrossType::extended_life, CrossType::after_hours_close), "NOCHSREA");
    EXPECT_EQ(letters(OrderState::live, OrderState::dead), "LD");
    EXPECT_EQ(letters(EventCode::start_of_day, EventCode::end_of_day), "SE");
    EXPECT_EQ(letters(CancelReason::regulatory_restriction, CancelReason::closed,
                      CancelReason::post_only_slid_for_nms,
                      CancelReason::post_only_slid_for_display, CancelReason::halted,
                      CancelReason::immediate_or_cancel, CancelReason::market_collars,
                      CancelReason::self_match_prevention, CancelReason::supervisory,
                      CancelReason::timeout, CancelReason::user_requested,
                      CancelReason::open_protection, CancelReason::system,
                      CancelReason::direct_listing_exceeds_offer), "DEFGHIKQSTUXZe");
    EXPECT_EQ(letters(LiquidityFlag::added, LiquidityFlag::closing_cross,
                      LiquidityFlag::retail_added_displayed, LiquidityFlag::halt_or_ipo_cross,
                      LiquidityFlag::after_hours_closing_cross, LiquidityFlag::added_hidden,
                      LiquidityFlag::rpi_added, LiquidityFlag::added_midpoint,
                      LiquidityFlag::halt_cross, LiquidityFlag::closing_cross_imbalance_only,
                      LiquidityFlag::opening_cross_imbalance_only, LiquidityFlag::removed_midpoint,
                      LiquidityFlag::passive_midpoint, LiquidityFlag::midpoint_extended_life,
                      LiquidityFlag::opening_cross, LiquidityFlag::removed_hidden_price_improving,
                      LiquidityFlag::retail_removed_midpoint, LiquidityFlag::removed,
                      LiquidityFlag::retail_removed_rpi,
                      LiquidityFlag::retail_removed_hidden_price_improving,
                      LiquidityFlag::added_reserve, LiquidityFlag::supplemental,
                      LiquidityFlag::added_improving_nbbo, LiquidityFlag::added_setting_qbbo,
                      LiquidityFlag::rpi_added_no_rpii, LiquidityFlag::added_pre_market,
                      LiquidityFlag::removed_pre_market,
                      LiquidityFlag::added_improving_nbbo_pre_market,
                      LiquidityFlag::added_hidden_pre_market), "ACeHiJjkKLMmNnOpqRrtu07812359");
    // The names between these run in the specification's order without a gap
    EXPECT_EQ(std::to_underlying(RejectReason::quote_unavailable), 0x01);
    EXPECT_EQ(std::to_underlying(RejectReason::halted), 0x07);
    EXPECT_EQ(std::to_underlying(RejectReason::iso_not_allowed), 0x08);
    EXPECT_EQ(std::to_underlying(RejectReason::other), 0x0F);
    EXPECT_EQ(std::to_underlying(RejectReason::invalid_price), 0x1D);
    EXPECT_EQ(std::to_underlying(RejectReason::risk_aggregate_exposure_exceeded), 0x20);
    EXPECT_EQ(std::to_underlying(RejectReason::risk_ipo_market_buy_not_allowed), 0x33);
    EXPECT_EQ(std::to_underlying(RejectReason::invalid_aiq), 0x40);
}

TEST(Ouch, EnterOrderBytes) {
    const auto expected = from<47>({
        'O', 0x00, 0x00, 0x00, 0x1F, 'B', 0x00, 0x00, 0x00, 0x64, 'A', 'A', 'P', 'L', ' ', ' ',
        ' ', ' ', 0x00, 0x00, 0x00, 0x00, 0x00, 0x2F, 0x4F, 0x54, '0', 'Y', 'P', 'N', 'N', '0',
        '0', '0', '0', '0', '0', '0', '7', '0', '1', ' ', ' ', ' ', ' ', 0x00, 0x00,
    });
    EXPECT_EQ(encoded(buy_aapl), expected);
    EXPECT_EQ(decode_enter_order(expected), buy_aapl);
}

TEST(Ouch, SizesAndOptionalAppendage) {
    const auto system_event = encoded(SystemEvent{});
    EXPECT_EQ(system_event.size(), 10U);
    expect_rejects(system_event, decode_system_event);
    // It is the one message with no appendage at all
    EXPECT_EQ(decode_system_event(with_appendage(SystemEvent{}, false, 0, {})), std::nullopt);
    for_each_with_options([](const auto& message, auto decode, bool always) {
        const auto sent = encoded(message);
        EXPECT_EQ(decode(sent), message);
        expect_rejects(sent, decode);
        const Bytes empty_appendage = with_appendage(message, always, 0, {});
        EXPECT_EQ(decode(empty_appendage), message);
        // The appendage must end where the message does
        EXPECT_TRUE(decode(with_appendage(message, always, 12, three_options)).has_value());
        EXPECT_EQ(decode(with_appendage(message, always, 11, three_options)), std::nullopt);
        EXPECT_EQ(decode(with_appendage(message, always, 13, three_options)), std::nullopt);
        EXPECT_EQ(decode(with_appendage(message, always, 1, {})), std::nullopt);
    });
    std::vector<std::size_t> sizes;
    for_each_with_options(
        [&sizes](const auto& message, auto, bool) { sizes.push_back(message.bytes); });
    EXPECT_EQ(sizes, (std::vector<std::size_t>{47, 40, 9, 1, 64, 68, 18, 36, 29, 13, 13}));
}

TEST(OuchOptions, TagsSeen) {
    for_each_with_options([](auto message, auto decode, bool always) {
        const Bytes three = with_appendage(message, always, three_options.size(), three_options);
        message.options = {.tags = {3, 12, 28}, .count = 3};
        EXPECT_EQ(decode(three), message);
    });
}

TEST(OuchOptions, CountsPastTheTagsItKeeps) {
    Bytes appendage;
    for (unsigned char tag = 1; tag <= 9; ++tag) {
        appendage.insert(appendage.end(), {std::byte{1}, std::byte{tag}});
    }
    EnterOrder expected = buy_aapl;
    expected.options = {.tags = {1, 2, 3, 4, 5, 6, 7, 8}, .count = 9};
    EXPECT_EQ(decode_enter_order(with_appendage(buy_aapl, true, 18, appendage)), expected);
    // As many empty options as the longest appendage holds
    Bytes longest(65'534, std::byte{1});
    expected.options = {.tags = {1, 1, 1, 1, 1, 1, 1, 1}, .count = 32'767};
    EXPECT_EQ(decode_enter_order(with_appendage(buy_aapl, true, 65'534, longest)), expected);
}

TEST(OuchOptions, MalformedElementRejects) {
    const std::vector<Bytes> malformed{
        bytes_of<1>({0}),                 // a length that leaves out its tag
        bytes_of<3>({0, 3, 1}),           // the same before more bytes
        bytes_of<1>({1}),                 // no room for the tag
        bytes_of<5>({5, 3, 0, 0, 0}),     // one byte past the end
        bytes_of<4>({2, 12, 'P', 2}),     // a good one before one with only its length
        bytes_of<6>({2, 12, 'P', 3, 28, 1}),
        bytes_of<2>({255, 3}),
    };
    for_each_with_options([&malformed](const auto& message, auto decode, bool always) {
        for (const Bytes& appendage : malformed) {
            EXPECT_EQ(decode(with_appendage(message, always, appendage.size(), appendage)),
                      std::nullopt)
                << appendage.size();
        }
    });
}

// Remembers the last message it was given
struct Everything {
    std::string seen;
    template <class Message>
    void on(const Message& message) {
        seen = rendered(message);
    }
};

TEST(Ouch, DispatchByDirection) {
    Everything client;
    Everything venue;
    const auto replace = encoded(ReplaceOrderRequest{.price = {},
                                                     .orig_user_ref_num = 31,
                                                     .user_ref_num = 32,
                                                     .quantity = 50,
                                                     .options = {},
                                                     .time_in_force = {},
                                                     .display = {},
                                                     .intermarket_sweep_eligibility = {},
                                                     .cl_ord_id = {}});
    const auto replaced = encoded(OrderReplaced{});
    EXPECT_EQ(dispatch_from_client(replace, client), Dispatch::handled);
    EXPECT_TRUE(
        client.seen.starts_with("ReplaceOrderRequest orig_user_ref_num=31 user_ref_num=32"));
    EXPECT_EQ(dispatch_from_venue(replaced, venue), Dispatch::handled);
    EXPECT_TRUE(venue.seen.starts_with("OrderReplaced "));
    EXPECT_EQ(dispatch_from_client(replaced, client), Dispatch::bad_size);
    EXPECT_EQ(dispatch_from_venue(replace, venue), Dispatch::bad_size);
    EXPECT_EQ(dispatch_from_client(encoded(AccountQueryRequest{}), client), Dispatch::handled);
    EXPECT_TRUE(client.seen.starts_with("AccountQueryRequest"));
    EXPECT_EQ(dispatch_from_venue(encoded(AccountQueryResponse{}), venue), Dispatch::handled);
    EXPECT_TRUE(venue.seen.starts_with("AccountQueryResponse"));
}

template <class Message, class Dispatcher>
void expect_handled(const Message& message, Dispatcher dispatch) {
    Everything handler;
    EXPECT_EQ(dispatch(encoded(message), handler), Dispatch::handled);
    EXPECT_EQ(handler.seen, rendered(message));
}

TEST(Ouch, DispatchReachesEveryType) {
    const auto client = [](const auto& bytes, auto& h) { return dispatch_from_client(bytes, h); };
    const auto venue = [](const auto& bytes, auto& h) { return dispatch_from_venue(bytes, h); };
    expect_handled(buy_aapl, client);
    expect_handled(ReplaceOrderRequest{}, client);
    expect_handled(CancelOrderRequest{}, client);
    expect_handled(AccountQueryRequest{}, client);
    expect_handled(SystemEvent{}, venue);
    expect_handled(OrderAccepted{}, venue);
    expect_handled(OrderReplaced{}, venue);
    expect_handled(OrderCanceled{}, venue);
    expect_handled(OrderExecuted{}, venue);
    expect_handled(Rejected{}, venue);
    expect_handled(CancelReject{}, venue);
    expect_handled(AccountQueryResponse{}, venue);
}

struct FillsOnly {
    std::uint32_t shares = 0;
    void on(const OrderExecuted& fill) { shares += fill.quantity; }
};

TEST(Ouch, DispatchSkipsWhatTheHandlerLeavesOut) {
    FillsOnly fills;
    OrderExecuted fill{};
    fill.quantity = 60;
    EXPECT_EQ(dispatch_from_venue(encoded(fill), fills), Dispatch::handled);
    EXPECT_EQ(fills.shares, 60U);
    EXPECT_EQ(dispatch_from_venue(encoded(OrderAccepted{}), fills), Dispatch::unhandled);
    EXPECT_EQ(dispatch_from_venue({}, fills), Dispatch::bad_size);
    EXPECT_EQ(dispatch_from_client({}, fills), Dispatch::bad_size);
    // Broken Trade and Modify Order Request are OUCH messages the system does not use
    EXPECT_EQ(dispatch_from_venue(from<1>({'B'}), fills), Dispatch::unknown_type);
    EXPECT_EQ(dispatch_from_client(from<1>({'M'}), fills), Dispatch::unknown_type);
}

#ifdef DARKSTAR_ASSERTIONS
TEST(Ouch, EncodingOptionsAsserts) {
    for_each_with_options([](auto message, auto, bool) {
        message.options.count = 1;
        EXPECT_DEATH(static_cast<void>(encoded(message)),
                     "assertion failed: value\\.options\\.count == 0");
    });
}
#endif

testkit::Gen<EnterOrder> any_enter_order() {
    return {[](testkit::Source& s) {
        return EnterOrder{
            .price = price64(s),
            .user_ref_num = u32(s),
            .quantity = u32(s),
            .options = {},
            .side = code<Side>(s),
            .symbol = text<8>(s),
            .time_in_force = code<TimeInForce>(s),
            .display = code<Display>(s),
            .capacity = code<Capacity>(s),
            .intermarket_sweep_eligibility = code<YesNo>(s),
            .cross_type = code<CrossType>(s),
            .cl_ord_id = text<14>(s)};
    }};
}

testkit::Gen<ReplaceOrderRequest> any_replace_order_request() {
    return {[](testkit::Source& s) {
        return ReplaceOrderRequest{
            .price = price64(s),
            .orig_user_ref_num = u32(s),
            .user_ref_num = u32(s),
            .quantity = u32(s),
            .options = {},
            .time_in_force = code<TimeInForce>(s),
            .display = code<Display>(s),
            .intermarket_sweep_eligibility = code<YesNo>(s),
            .cl_ord_id = text<14>(s)};
    }};
}

testkit::Gen<CancelOrderRequest> any_cancel_order_request() {
    return {[](testkit::Source& s) {
        return CancelOrderRequest{
            .user_ref_num = u32(s),
            .quantity = u32(s),
            .options = {}};
    }};
}

testkit::Gen<SystemEvent> any_system_event() {
    return {[](testkit::Source& s) {
        return SystemEvent{
            .time = time64(s),
            .event_code = code<EventCode>(s)};
    }};
}

testkit::Gen<OrderAccepted> any_order_accepted() {
    return {[](testkit::Source& s) {
        return OrderAccepted{
            .time = time64(s),
            .price = price64(s),
            .ref = u64(s),
            .user_ref_num = u32(s),
            .quantity = u32(s),
            .options = {},
            .side = code<Side>(s),
            .symbol = text<8>(s),
            .time_in_force = code<TimeInForce>(s),
            .display = code<Display>(s),
            .capacity = code<Capacity>(s),
            .intermarket_sweep_eligibility = code<YesNo>(s),
            .cross_type = code<CrossType>(s),
            .order_state = code<OrderState>(s),
            .cl_ord_id = text<14>(s)};
    }};
}

testkit::Gen<OrderReplaced> any_order_replaced() {
    return {[](testkit::Source& s) {
        return OrderReplaced{
            .time = time64(s),
            .price = price64(s),
            .ref = u64(s),
            .orig_user_ref_num = u32(s),
            .user_ref_num = u32(s),
            .quantity = u32(s),
            .options = {},
            .side = code<Side>(s),
            .symbol = text<8>(s),
            .time_in_force = code<TimeInForce>(s),
            .display = code<Display>(s),
            .capacity = code<Capacity>(s),
            .intermarket_sweep_eligibility = code<YesNo>(s),
            .cross_type = code<CrossType>(s),
            .order_state = code<OrderState>(s),
            .cl_ord_id = text<14>(s)};
    }};
}

testkit::Gen<OrderCanceled> any_order_canceled() {
    return {[](testkit::Source& s) {
        return OrderCanceled{
            .time = time64(s),
            .user_ref_num = u32(s),
            .quantity = u32(s),
            .options = {},
            .reason = code<CancelReason>(s)};
    }};
}

testkit::Gen<OrderExecuted> any_order_executed() {
    return {[](testkit::Source& s) {
        return OrderExecuted{
            .time = time64(s),
            .price = price64(s),
            .match = u64(s),
            .user_ref_num = u32(s),
            .quantity = u32(s),
            .options = {},
            .liquidity_flag = code<LiquidityFlag>(s)};
    }};
}

testkit::Gen<Rejected> any_rejected() {
    return {[](testkit::Source& s) {
        return Rejected{
            .time = time64(s),
            .user_ref_num = u32(s),
            .reason = code<RejectReason>(s),
            .options = {},
            .cl_ord_id = text<14>(s)};
    }};
}

testkit::Gen<CancelReject> any_cancel_reject() {
    return {[](testkit::Source& s) {
        return CancelReject{
            .time = time64(s),
            .user_ref_num = u32(s),
            .options = {}};
    }};
}

testkit::Gen<AccountQueryResponse> any_account_query_response() {
    return {[](testkit::Source& s) {
        return AccountQueryResponse{
            .time = time64(s),
            .next_user_ref_num = u32(s),
            .options = {}};
    }};
}

DARKSTAR_PROPERTY(Ouch, EnterOrderRoundTrips, any_enter_order(), [](const EnterOrder& v) {
    return round_trips(v, decode_enter_order);
});

DARKSTAR_PROPERTY(Ouch, ReplaceOrderRequestRoundTrips, any_replace_order_request(),
                  [](const ReplaceOrderRequest& v) {
    return round_trips(v, decode_replace_order_request);
});

DARKSTAR_PROPERTY(Ouch, CancelOrderRequestRoundTrips, any_cancel_order_request(),
                  [](const CancelOrderRequest& v) {
    return round_trips(v, decode_cancel_order_request);
});

DARKSTAR_PROPERTY(Ouch, SystemEventRoundTrips, any_system_event(), [](const SystemEvent& v) {
    return round_trips(v, decode_system_event);
});

DARKSTAR_PROPERTY(Ouch, OrderAcceptedRoundTrips, any_order_accepted(), [](const OrderAccepted& v) {
    return round_trips(v, decode_order_accepted);
});

DARKSTAR_PROPERTY(Ouch, OrderReplacedRoundTrips, any_order_replaced(), [](const OrderReplaced& v) {
    return round_trips(v, decode_order_replaced);
});

DARKSTAR_PROPERTY(Ouch, OrderCanceledRoundTrips, any_order_canceled(), [](const OrderCanceled& v) {
    return round_trips(v, decode_order_canceled);
});

DARKSTAR_PROPERTY(Ouch, OrderExecutedRoundTrips, any_order_executed(), [](const OrderExecuted& v) {
    return round_trips(v, decode_order_executed);
});

DARKSTAR_PROPERTY(Ouch, RejectedRoundTrips, any_rejected(), [](const Rejected& v) {
    return round_trips(v, decode_rejected);
});

DARKSTAR_PROPERTY(Ouch, CancelRejectRoundTrips, any_cancel_reject(), [](const CancelReject& v) {
    return round_trips(v, decode_cancel_reject);
});

DARKSTAR_PROPERTY(Ouch, AccountQueryResponseRoundTrips, any_account_query_response(),
                  [](const AccountQueryResponse& v) {
    return round_trips(v, decode_account_query_response);
});

TEST(Ouch, Renders) {
    EXPECT_EQ(rendered(buy_aapl),
              "EnterOrder user_ref_num=31 side=B quantity=100 symbol=\"AAPL    \" price=3100500 "
              "time_in_force=0 display=Y capacity=P intermarket_sweep_eligibility=N cross_type=N "
              "cl_ord_id=\"0000000701    \" options=0");
    Rejected rejected{};
    rejected.reason = RejectReason::invalid_price;
    rejected.cl_ord_id = epoch7_thread1;
    rejected.options = {.tags = {3, 12, 28, 1, 2, 4, 5, 6}, .count = 9};
    EXPECT_EQ(rendered(rejected),
              "Rejected time=0 user_ref_num=0 reason=29 cl_ord_id=\"0000000701    \" options=9 "
              "tags=3,12,28,1,2,4,5,6");
}

static_assert(plain<EnterOrder, ReplaceOrderRequest, CancelOrderRequest, AccountQueryRequest,
                    SystemEvent, OrderAccepted, OrderReplaced, OrderCanceled, OrderExecuted,
                    Rejected, CancelReject, AccountQueryResponse>);

}  // namespace
}  // namespace darkstar::messages::ouch
