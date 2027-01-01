#pragma once

#include "darkstar/messages/Dispatch.h"
#include "darkstar/messages/Fields.h"
#include "darkstar/messages/Types.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace darkstar::messages::ouch {

// The first byte of each message, whose letters mean different things in each direction
enum class FromClient : char {
    enter_order = 'O',
    replace_order_request = 'U',
    cancel_order_request = 'X',
    account_query_request = 'Q',
};

[[nodiscard]] constexpr bool is_defined(FromClient value) noexcept {
    switch (value) {
    case FromClient::enter_order:
    case FromClient::replace_order_request:
    case FromClient::cancel_order_request:
    case FromClient::account_query_request:
        return true;
    }
    return false;
}

enum class FromVenue : char {
    system_event = 'S',
    order_accepted = 'A',
    order_replaced = 'U',
    order_canceled = 'C',
    order_executed = 'E',
    rejected = 'J',
    cancel_reject = 'I',
    account_query_response = 'Q',
};

[[nodiscard]] constexpr bool is_defined(FromVenue value) noexcept {
    switch (value) {
    case FromVenue::system_event:
    case FromVenue::order_accepted:
    case FromVenue::order_replaced:
    case FromVenue::order_canceled:
    case FromVenue::order_executed:
    case FromVenue::rejected:
    case FromVenue::cancel_reject:
    case FromVenue::account_query_response:
        return true;
    }
    return false;
}

enum class Side : char {
    buy = 'B',
    sell = 'S',
    sell_short = 'T',
    sell_short_exempt = 'E',
};

[[nodiscard]] constexpr bool is_defined(Side value) noexcept {
    switch (value) {
    case Side::buy:
    case Side::sell:
    case Side::sell_short:
    case Side::sell_short_exempt:
        return true;
    }
    return false;
}

enum class TimeInForce : char {
    day = '0',
    immediate_or_cancel = '3',
    extended_hours = '5',
    until_expire_time = '6',
    after_hours = 'E',
};

[[nodiscard]] constexpr bool is_defined(TimeInForce value) noexcept {
    switch (value) {
    case TimeInForce::day:
    case TimeInForce::immediate_or_cancel:
    case TimeInForce::extended_hours:
    case TimeInForce::until_expire_time:
    case TimeInForce::after_hours:
        return true;
    }
    return false;
}

// Only the venue uses conformant, though is_defined accepts it in an order too
enum class Display : char {
    visible = 'Y',
    hidden = 'N',
    attributable = 'A',
    conformant = 'Z',
};

[[nodiscard]] constexpr bool is_defined(Display value) noexcept {
    switch (value) {
    case Display::visible:
    case Display::hidden:
    case Display::attributable:
    case Display::conformant:
        return true;
    }
    return false;
}

enum class Capacity : char {
    agency = 'A',
    principal = 'P',
    riskless = 'R',
    other = 'O',
};

[[nodiscard]] constexpr bool is_defined(Capacity value) noexcept {
    switch (value) {
    case Capacity::agency:
    case Capacity::principal:
    case Capacity::riskless:
    case Capacity::other:
        return true;
    }
    return false;
}

enum class CrossType : char {
    continuous = 'N',
    opening = 'O',
    closing = 'C',
    halted_or_ipo = 'H',
    supplemental = 'S',
    retail = 'R',
    extended_life = 'E',
    after_hours_close = 'A',
};

[[nodiscard]] constexpr bool is_defined(CrossType value) noexcept {
    switch (value) {
    case CrossType::continuous:
    case CrossType::opening:
    case CrossType::closing:
    case CrossType::halted_or_ipo:
    case CrossType::supplemental:
    case CrossType::retail:
    case CrossType::extended_life:
    case CrossType::after_hours_close:
        return true;
    }
    return false;
}

// A dead order was accepted and canceled at once, and nothing more will come for it
enum class OrderState : char {
    live = 'L',
    dead = 'D',
};

[[nodiscard]] constexpr bool is_defined(OrderState value) noexcept {
    switch (value) {
    case OrderState::live:
    case OrderState::dead:
        return true;
    }
    return false;
}

enum class EventCode : char {
    start_of_day = 'S',
    end_of_day = 'E',
};

[[nodiscard]] constexpr bool is_defined(EventCode value) noexcept {
    switch (value) {
    case EventCode::start_of_day:
    case EventCode::end_of_day:
        return true;
    }
    return false;
}

enum class CancelReason : char {
    regulatory_restriction = 'D',
    closed = 'E',
    post_only_slid_for_nms = 'F',
    post_only_slid_for_display = 'G',
    halted = 'H',
    immediate_or_cancel = 'I',
    market_collars = 'K',
    self_match_prevention = 'Q',
    supervisory = 'S',
    timeout = 'T',
    user_requested = 'U',
    open_protection = 'X',
    system = 'Z',
    direct_listing_exceeds_offer = 'e',
};

[[nodiscard]] constexpr bool is_defined(CancelReason value) noexcept {
    switch (value) {
    case CancelReason::regulatory_restriction:
    case CancelReason::closed:
    case CancelReason::post_only_slid_for_nms:
    case CancelReason::post_only_slid_for_display:
    case CancelReason::halted:
    case CancelReason::immediate_or_cancel:
    case CancelReason::market_collars:
    case CancelReason::self_match_prevention:
    case CancelReason::supervisory:
    case CancelReason::timeout:
    case CancelReason::user_requested:
    case CancelReason::open_protection:
    case CancelReason::system:
    case CancelReason::direct_listing_exceeds_offer:
        return true;
    }
    return false;
}

// RPI is a retail price improving order
enum class LiquidityFlag : char {
    added = 'A',
    closing_cross = 'C',
    retail_added_displayed = 'e',
    halt_or_ipo_cross = 'H',
    after_hours_closing_cross = 'i',
    added_hidden = 'J',
    rpi_added = 'j',
    added_midpoint = 'k',
    halt_cross = 'K',
    closing_cross_imbalance_only = 'L',
    opening_cross_imbalance_only = 'M',
    removed_midpoint = 'm',
    passive_midpoint = 'N',
    midpoint_extended_life = 'n',
    opening_cross = 'O',
    removed_hidden_price_improving = 'p',
    retail_removed_midpoint = 'q',
    removed = 'R',
    retail_removed_rpi = 'r',
    retail_removed_hidden_price_improving = 't',
    added_reserve = 'u',
    supplemental = '0',
    added_improving_nbbo = '7',
    added_setting_qbbo = '8',
    rpi_added_no_rpii = '1',
    added_pre_market = '2',
    removed_pre_market = '3',
    added_improving_nbbo_pre_market = '5',
    added_hidden_pre_market = '9',
};

[[nodiscard]] constexpr bool is_defined(LiquidityFlag value) noexcept {
    switch (value) {
    case LiquidityFlag::added:
    case LiquidityFlag::closing_cross:
    case LiquidityFlag::retail_added_displayed:
    case LiquidityFlag::halt_or_ipo_cross:
    case LiquidityFlag::after_hours_closing_cross:
    case LiquidityFlag::added_hidden:
    case LiquidityFlag::rpi_added:
    case LiquidityFlag::added_midpoint:
    case LiquidityFlag::halt_cross:
    case LiquidityFlag::closing_cross_imbalance_only:
    case LiquidityFlag::opening_cross_imbalance_only:
    case LiquidityFlag::removed_midpoint:
    case LiquidityFlag::passive_midpoint:
    case LiquidityFlag::midpoint_extended_life:
    case LiquidityFlag::opening_cross:
    case LiquidityFlag::removed_hidden_price_improving:
    case LiquidityFlag::retail_removed_midpoint:
    case LiquidityFlag::removed:
    case LiquidityFlag::retail_removed_rpi:
    case LiquidityFlag::retail_removed_hidden_price_improving:
    case LiquidityFlag::added_reserve:
    case LiquidityFlag::supplemental:
    case LiquidityFlag::added_improving_nbbo:
    case LiquidityFlag::added_setting_qbbo:
    case LiquidityFlag::rpi_added_no_rpii:
    case LiquidityFlag::added_pre_market:
    case LiquidityFlag::removed_pre_market:
    case LiquidityFlag::added_improving_nbbo_pre_market:
    case LiquidityFlag::added_hidden_pre_market:
        return true;
    }
    return false;
}

// Two bytes because the field is
enum class RejectReason : std::uint16_t {  // NOLINT(performance-enum-size)
    quote_unavailable = 0x01,
    destination_closed = 0x02,
    invalid_display = 0x03,
    invalid_max_floor = 0x04,
    invalid_peg_type = 0x05,
    fat_finger = 0x06,
    halted = 0x07,
    iso_not_allowed = 0x08,
    invalid_side = 0x09,
    processing_error = 0x0A,
    cancel_pending = 0x0B,
    firm_not_authorized = 0x0C,
    invalid_min_quantity = 0x0D,
    no_closing_reference_price = 0x0E,
    other = 0x0F,
    cancel_not_allowed = 0x10,
    pegging_not_allowed = 0x11,
    crossed_market = 0x12,
    invalid_quantity = 0x13,
    invalid_cross_order = 0x14,
    replace_not_allowed = 0x15,
    routing_not_allowed = 0x16,
    invalid_symbol = 0x17,
    test = 0x18,
    late_loc_too_aggressive = 0x19,
    retail_not_allowed = 0x1A,
    invalid_midpoint_post_only_price = 0x1B,
    invalid_destination = 0x1C,
    invalid_price = 0x1D,
    shares_exceed_threshold = 0x1E,
    exceeds_maximum_notional_value = 0x1F,
    risk_aggregate_exposure_exceeded = 0x20,
    risk_market_impact = 0x21,
    risk_restricted_stock = 0x22,
    risk_short_sell_restricted = 0x23,
    risk_iso_not_allowed = 0x24,
    risk_exceeds_adv_limit = 0x25,
    risk_fat_finger = 0x26,
    risk_locate_required = 0x27,
    risk_symbol_message_rate = 0x28,
    risk_port_message_rate = 0x29,
    risk_duplicate_message_rate = 0x2A,
    risk_short_sell_not_allowed = 0x2B,
    risk_market_order_not_allowed = 0x2C,
    risk_pre_market_not_allowed = 0x2D,
    risk_post_market_not_allowed = 0x2E,
    risk_short_sell_exempt_not_allowed = 0x2F,
    risk_single_order_notional_exceeded = 0x30,
    risk_max_quantity_exceeded = 0x31,
    reg_sho_state_not_available = 0x32,
    risk_ipo_market_buy_not_allowed = 0x33,
    invalid_aiq = 0x40,
};

// Every number up to the last risk reason is taken, then one stands alone
[[nodiscard]] constexpr bool is_defined(RejectReason value) noexcept {
    return (value >= RejectReason::quote_unavailable &&
            value <= RejectReason::risk_ipo_market_buy_not_allowed) ||
           value == RejectReason::invalid_aiq;
}

// The options a message carried. Nothing here sends any, and the venue refuses orders that do. The
// tags come first because a count in front of them slows every decode
struct OptionsSeen {
    // The first eight, in order
    std::array<std::uint8_t, 8> tags{};
    std::uint16_t count = 0;
    bool operator==(const OptionsSeen&) const = default;
};

namespace layout::enter_order {
inline constexpr Code<FromClient, 0> type;
inline constexpr BigEndian<std::uint32_t, 1> user_ref_num;
inline constexpr Code<Side, 5> side;
inline constexpr BigEndian<std::uint32_t, 6> quantity;
inline constexpr Alpha<8, 10> symbol;
inline constexpr PriceField<8, 18> price;
inline constexpr Code<TimeInForce, 26> time_in_force;
inline constexpr Code<Display, 27> display;
inline constexpr Code<Capacity, 28> capacity;
inline constexpr Code<YesNo, 29> intermarket_sweep_eligibility;
inline constexpr Code<CrossType, 30> cross_type;
inline constexpr Alpha<14, 31> cl_ord_id;
inline constexpr BigEndian<std::uint16_t, 45> appendage_length;
inline constexpr std::size_t bytes = 47;
static_assert(tiling_error(bytes, type, user_ref_num, side, quantity, symbol, price, time_in_force,
                           display, capacity, intermarket_sweep_eligibility, cross_type, cl_ord_id,
                           appendage_length) == 0);
}  // namespace layout::enter_order

namespace layout::replace_order_request {
inline constexpr Code<FromClient, 0> type;
inline constexpr BigEndian<std::uint32_t, 1> orig_user_ref_num;
inline constexpr BigEndian<std::uint32_t, 5> user_ref_num;
inline constexpr BigEndian<std::uint32_t, 9> quantity;
inline constexpr PriceField<8, 13> price;
inline constexpr Code<TimeInForce, 21> time_in_force;
inline constexpr Code<Display, 22> display;
inline constexpr Code<YesNo, 23> intermarket_sweep_eligibility;
inline constexpr Alpha<14, 24> cl_ord_id;
inline constexpr BigEndian<std::uint16_t, 38> appendage_length;
inline constexpr std::size_t bytes = 40;
static_assert(tiling_error(bytes, type, orig_user_ref_num, user_ref_num, quantity, price,
                           time_in_force, display, intermarket_sweep_eligibility, cl_ord_id,
                           appendage_length) == 0);
}  // namespace layout::replace_order_request

namespace layout::cancel_order_request {
inline constexpr Code<FromClient, 0> type;
inline constexpr BigEndian<std::uint32_t, 1> user_ref_num;
inline constexpr BigEndian<std::uint32_t, 5> quantity;
inline constexpr std::size_t bytes = 9;
static_assert(tiling_error(bytes, type, user_ref_num, quantity) == 0);
}  // namespace layout::cancel_order_request

namespace layout::account_query_request {
inline constexpr Code<FromClient, 0> type;
inline constexpr std::size_t bytes = 1;
static_assert(tiling_error(bytes, type) == 0);
}  // namespace layout::account_query_request

namespace layout::system_event {
inline constexpr Code<FromVenue, 0> type;
inline constexpr TimeField<8, 1> time;
inline constexpr Code<EventCode, 9> event_code;
inline constexpr std::size_t bytes = 10;
static_assert(tiling_error(bytes, type, time, event_code) == 0);
}  // namespace layout::system_event

namespace layout::order_accepted {
inline constexpr Code<FromVenue, 0> type;
inline constexpr TimeField<8, 1> time;
inline constexpr BigEndian<std::uint32_t, 9> user_ref_num;
inline constexpr Code<Side, 13> side;
inline constexpr BigEndian<std::uint32_t, 14> quantity;
inline constexpr Alpha<8, 18> symbol;
inline constexpr PriceField<8, 26> price;
inline constexpr Code<TimeInForce, 34> time_in_force;
inline constexpr Code<Display, 35> display;
inline constexpr BigEndian<std::uint64_t, 36> ref;
inline constexpr Code<Capacity, 44> capacity;
inline constexpr Code<YesNo, 45> intermarket_sweep_eligibility;
inline constexpr Code<CrossType, 46> cross_type;
inline constexpr Code<OrderState, 47> order_state;
inline constexpr Alpha<14, 48> cl_ord_id;
inline constexpr BigEndian<std::uint16_t, 62> appendage_length;
inline constexpr std::size_t bytes = 64;
static_assert(tiling_error(bytes, type, time, user_ref_num, side, quantity, symbol, price,
                           time_in_force, display, ref, capacity, intermarket_sweep_eligibility,
                           cross_type, order_state, cl_ord_id, appendage_length) == 0);
}  // namespace layout::order_accepted

namespace layout::order_replaced {
inline constexpr Code<FromVenue, 0> type;
inline constexpr TimeField<8, 1> time;
inline constexpr BigEndian<std::uint32_t, 9> orig_user_ref_num;
inline constexpr BigEndian<std::uint32_t, 13> user_ref_num;
inline constexpr Code<Side, 17> side;
inline constexpr BigEndian<std::uint32_t, 18> quantity;
inline constexpr Alpha<8, 22> symbol;
inline constexpr PriceField<8, 30> price;
inline constexpr Code<TimeInForce, 38> time_in_force;
inline constexpr Code<Display, 39> display;
inline constexpr BigEndian<std::uint64_t, 40> ref;
inline constexpr Code<Capacity, 48> capacity;
inline constexpr Code<YesNo, 49> intermarket_sweep_eligibility;
inline constexpr Code<CrossType, 50> cross_type;
inline constexpr Code<OrderState, 51> order_state;
inline constexpr Alpha<14, 52> cl_ord_id;
inline constexpr BigEndian<std::uint16_t, 66> appendage_length;
inline constexpr std::size_t bytes = 68;
static_assert(tiling_error(bytes, type, time, orig_user_ref_num, user_ref_num, side, quantity,
                           symbol, price, time_in_force, display, ref, capacity,
                           intermarket_sweep_eligibility, cross_type, order_state, cl_ord_id,
                           appendage_length) == 0);
}  // namespace layout::order_replaced

namespace layout::order_canceled {
inline constexpr Code<FromVenue, 0> type;
inline constexpr TimeField<8, 1> time;
inline constexpr BigEndian<std::uint32_t, 9> user_ref_num;
inline constexpr BigEndian<std::uint32_t, 13> quantity;
inline constexpr Code<CancelReason, 17> reason;
inline constexpr std::size_t bytes = 18;
static_assert(tiling_error(bytes, type, time, user_ref_num, quantity, reason) == 0);
}  // namespace layout::order_canceled

namespace layout::order_executed {
inline constexpr Code<FromVenue, 0> type;
inline constexpr TimeField<8, 1> time;
inline constexpr BigEndian<std::uint32_t, 9> user_ref_num;
inline constexpr BigEndian<std::uint32_t, 13> quantity;
inline constexpr PriceField<8, 17> price;
inline constexpr Code<LiquidityFlag, 25> liquidity_flag;
inline constexpr BigEndian<std::uint64_t, 26> match;
inline constexpr BigEndian<std::uint16_t, 34> appendage_length;
inline constexpr std::size_t bytes = 36;
static_assert(tiling_error(bytes, type, time, user_ref_num, quantity, price, liquidity_flag, match,
                           appendage_length) == 0);
}  // namespace layout::order_executed

namespace layout::rejected {
inline constexpr Code<FromVenue, 0> type;
inline constexpr TimeField<8, 1> time;
inline constexpr BigEndian<std::uint32_t, 9> user_ref_num;
inline constexpr Code<RejectReason, 13> reason;
inline constexpr Alpha<14, 15> cl_ord_id;
inline constexpr std::size_t bytes = 29;
static_assert(tiling_error(bytes, type, time, user_ref_num, reason, cl_ord_id) == 0);
}  // namespace layout::rejected

namespace layout::cancel_reject {
inline constexpr Code<FromVenue, 0> type;
inline constexpr TimeField<8, 1> time;
inline constexpr BigEndian<std::uint32_t, 9> user_ref_num;
inline constexpr std::size_t bytes = 13;
static_assert(tiling_error(bytes, type, time, user_ref_num) == 0);
}  // namespace layout::cancel_reject

namespace layout::account_query_response {
inline constexpr Code<FromVenue, 0> type;
inline constexpr TimeField<8, 1> time;
inline constexpr BigEndian<std::uint32_t, 9> next_user_ref_num;
inline constexpr std::size_t bytes = 13;
static_assert(tiling_error(bytes, type, time, next_user_ref_num) == 0);
}  // namespace layout::account_query_response

// In each struct bytes is the message's size as this system sends it: without options, and without
// the appendage length where that is optional

struct EnterOrder {
    static constexpr FromClient type = FromClient::enter_order;
    static constexpr std::size_t bytes = layout::enter_order::bytes;
    Price price{};
    std::uint32_t user_ref_num{};
    std::uint32_t quantity{};
    OptionsSeen options{};
    Side side{};
    Symbol symbol{};
    TimeInForce time_in_force{};
    Display display{};
    Capacity capacity{};
    YesNo intermarket_sweep_eligibility{};
    CrossType cross_type{};
    ClOrdId cl_ord_id{};
    bool operator==(const EnterOrder&) const = default;
};

struct ReplaceOrderRequest {
    static constexpr FromClient type = FromClient::replace_order_request;
    static constexpr std::size_t bytes = layout::replace_order_request::bytes;
    Price price{};
    std::uint32_t orig_user_ref_num{};
    std::uint32_t user_ref_num{};
    std::uint32_t quantity{};
    OptionsSeen options{};
    TimeInForce time_in_force{};
    Display display{};
    YesNo intermarket_sweep_eligibility{};
    ClOrdId cl_ord_id{};
    bool operator==(const ReplaceOrderRequest&) const = default;
};

struct CancelOrderRequest {
    static constexpr FromClient type = FromClient::cancel_order_request;
    static constexpr std::size_t bytes = layout::cancel_order_request::bytes;
    std::uint32_t user_ref_num{};
    std::uint32_t quantity{};
    OptionsSeen options{};
    bool operator==(const CancelOrderRequest&) const = default;
};

struct AccountQueryRequest {
    static constexpr FromClient type = FromClient::account_query_request;
    static constexpr std::size_t bytes = layout::account_query_request::bytes;
    OptionsSeen options{};
    bool operator==(const AccountQueryRequest&) const = default;
};

struct SystemEvent {
    static constexpr FromVenue type = FromVenue::system_event;
    static constexpr std::size_t bytes = layout::system_event::bytes;
    DayNanos time{};
    EventCode event_code{};
    bool operator==(const SystemEvent&) const = default;
};

struct OrderAccepted {
    static constexpr FromVenue type = FromVenue::order_accepted;
    static constexpr std::size_t bytes = layout::order_accepted::bytes;
    DayNanos time{};
    Price price{};
    std::uint64_t ref{};
    std::uint32_t user_ref_num{};
    std::uint32_t quantity{};
    OptionsSeen options{};
    Side side{};
    Symbol symbol{};
    TimeInForce time_in_force{};
    Display display{};
    Capacity capacity{};
    YesNo intermarket_sweep_eligibility{};
    CrossType cross_type{};
    OrderState order_state{};
    ClOrdId cl_ord_id{};
    bool operator==(const OrderAccepted&) const = default;
};

struct OrderReplaced {
    static constexpr FromVenue type = FromVenue::order_replaced;
    static constexpr std::size_t bytes = layout::order_replaced::bytes;
    DayNanos time{};
    Price price{};
    std::uint64_t ref{};
    std::uint32_t orig_user_ref_num{};
    std::uint32_t user_ref_num{};
    std::uint32_t quantity{};
    OptionsSeen options{};
    Side side{};
    Symbol symbol{};
    TimeInForce time_in_force{};
    Display display{};
    Capacity capacity{};
    YesNo intermarket_sweep_eligibility{};
    CrossType cross_type{};
    OrderState order_state{};
    ClOrdId cl_ord_id{};
    bool operator==(const OrderReplaced&) const = default;
};

struct OrderCanceled {
    static constexpr FromVenue type = FromVenue::order_canceled;
    static constexpr std::size_t bytes = layout::order_canceled::bytes;
    DayNanos time{};
    std::uint32_t user_ref_num{};
    std::uint32_t quantity{};
    OptionsSeen options{};
    CancelReason reason{};
    bool operator==(const OrderCanceled&) const = default;
};

struct OrderExecuted {
    static constexpr FromVenue type = FromVenue::order_executed;
    static constexpr std::size_t bytes = layout::order_executed::bytes;
    DayNanos time{};
    Price price{};
    std::uint64_t match{};
    std::uint32_t user_ref_num{};
    std::uint32_t quantity{};
    OptionsSeen options{};
    LiquidityFlag liquidity_flag{};
    bool operator==(const OrderExecuted&) const = default;
};

struct Rejected {
    static constexpr FromVenue type = FromVenue::rejected;
    static constexpr std::size_t bytes = layout::rejected::bytes;
    DayNanos time{};
    std::uint32_t user_ref_num{};
    RejectReason reason{};
    OptionsSeen options{};
    ClOrdId cl_ord_id{};
    bool operator==(const Rejected&) const = default;
};

struct CancelReject {
    static constexpr FromVenue type = FromVenue::cancel_reject;
    static constexpr std::size_t bytes = layout::cancel_reject::bytes;
    DayNanos time{};
    std::uint32_t user_ref_num{};
    OptionsSeen options{};
    bool operator==(const CancelReject&) const = default;
};

struct AccountQueryResponse {
    static constexpr FromVenue type = FromVenue::account_query_response;
    static constexpr std::size_t bytes = layout::account_query_response::bytes;
    DayNanos time{};
    std::uint32_t next_user_ref_num{};
    OptionsSeen options{};
    bool operator==(const AccountQueryResponse&) const = default;
};

// Nothing for another type, a wrong size, or options that do not fill the message's end exactly
[[nodiscard]] std::optional<EnterOrder> decode_enter_order(
    std::span<const std::byte> message) noexcept;
[[nodiscard]] std::optional<ReplaceOrderRequest> decode_replace_order_request(
    std::span<const std::byte> message) noexcept;
[[nodiscard]] std::optional<CancelOrderRequest> decode_cancel_order_request(
    std::span<const std::byte> message) noexcept;
[[nodiscard]] std::optional<AccountQueryRequest> decode_account_query_request(
    std::span<const std::byte> message) noexcept;
[[nodiscard]] std::optional<SystemEvent> decode_system_event(
    std::span<const std::byte> message) noexcept;
[[nodiscard]] std::optional<OrderAccepted> decode_order_accepted(
    std::span<const std::byte> message) noexcept;
[[nodiscard]] std::optional<OrderReplaced> decode_order_replaced(
    std::span<const std::byte> message) noexcept;
[[nodiscard]] std::optional<OrderCanceled> decode_order_canceled(
    std::span<const std::byte> message) noexcept;
[[nodiscard]] std::optional<OrderExecuted> decode_order_executed(
    std::span<const std::byte> message) noexcept;
[[nodiscard]] std::optional<Rejected> decode_rejected(std::span<const std::byte> message) noexcept;
[[nodiscard]] std::optional<CancelReject> decode_cancel_reject(
    std::span<const std::byte> message) noexcept;
[[nodiscard]] std::optional<AccountQueryResponse> decode_account_query_response(
    std::span<const std::byte> message) noexcept;

// The message must carry no options
void encode(const EnterOrder& value, std::span<std::byte, EnterOrder::bytes> out) noexcept;
void encode(const ReplaceOrderRequest& value,
            std::span<std::byte, ReplaceOrderRequest::bytes> out) noexcept;
void encode(const CancelOrderRequest& value,
            std::span<std::byte, CancelOrderRequest::bytes> out) noexcept;
void encode(const AccountQueryRequest& value,
            std::span<std::byte, AccountQueryRequest::bytes> out) noexcept;
void encode(const SystemEvent& value, std::span<std::byte, SystemEvent::bytes> out) noexcept;
void encode(const OrderAccepted& value, std::span<std::byte, OrderAccepted::bytes> out) noexcept;
void encode(const OrderReplaced& value, std::span<std::byte, OrderReplaced::bytes> out) noexcept;
void encode(const OrderCanceled& value, std::span<std::byte, OrderCanceled::bytes> out) noexcept;
void encode(const OrderExecuted& value, std::span<std::byte, OrderExecuted::bytes> out) noexcept;
void encode(const Rejected& value, std::span<std::byte, Rejected::bytes> out) noexcept;
void encode(const CancelReject& value, std::span<std::byte, CancelReject::bytes> out) noexcept;
void encode(const AccountQueryResponse& value,
            std::span<std::byte, AccountQueryResponse::bytes> out) noexcept;

// Decodes the message and passes it to handler.on, for the types the handler has an on for.
// Malformed options count as a bad size
template <class Handler>
[[nodiscard]] Dispatch dispatch_from_client(std::span<const std::byte> message, Handler& handler) {
    if (message.empty()) {
        return Dispatch::bad_size;
    }
    switch (read(message, Code<FromClient, 0>{})) {
    case FromClient::enter_order:
        return messages::detail::deliver<decode_enter_order>(message, handler);
    case FromClient::replace_order_request:
        return messages::detail::deliver<decode_replace_order_request>(message, handler);
    case FromClient::cancel_order_request:
        return messages::detail::deliver<decode_cancel_order_request>(message, handler);
    case FromClient::account_query_request:
        return messages::detail::deliver<decode_account_query_request>(message, handler);
    }
    return Dispatch::unknown_type;
}

template <class Handler>
[[nodiscard]] Dispatch dispatch_from_venue(std::span<const std::byte> message, Handler& handler) {
    if (message.empty()) {
        return Dispatch::bad_size;
    }
    switch (read(message, Code<FromVenue, 0>{})) {
    case FromVenue::system_event:
        return messages::detail::deliver<decode_system_event>(message, handler);
    case FromVenue::order_accepted:
        return messages::detail::deliver<decode_order_accepted>(message, handler);
    case FromVenue::order_replaced:
        return messages::detail::deliver<decode_order_replaced>(message, handler);
    case FromVenue::order_canceled:
        return messages::detail::deliver<decode_order_canceled>(message, handler);
    case FromVenue::order_executed:
        return messages::detail::deliver<decode_order_executed>(message, handler);
    case FromVenue::rejected:
        return messages::detail::deliver<decode_rejected>(message, handler);
    case FromVenue::cancel_reject:
        return messages::detail::deliver<decode_cancel_reject>(message, handler);
    case FromVenue::account_query_response:
        return messages::detail::deliver<decode_account_query_response>(message, handler);
    }
    return Dispatch::unknown_type;
}

}  // namespace darkstar::messages::ouch
