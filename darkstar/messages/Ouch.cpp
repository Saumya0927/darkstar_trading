#include "darkstar/messages/Ouch.h"

#include "darkstar/platform/Assert.h"

namespace darkstar::messages::ouch {

namespace {

constexpr BigEndian<std::uint16_t, 0> appendage_length;

// Reads an appendage length and the options that must fill the rest. Each option is a length that
// counts what follows it, a tag and a value. Kept out of line to leave the decoders small enough
// to inline
[[gnu::noinline]] std::optional<OptionsSeen> walk_options(
    std::span<const std::byte> rest) noexcept {
    constexpr BigEndian<std::uint8_t, 0> option_length;
    constexpr BigEndian<std::uint8_t, 1> tag;
    if (rest.size() < appendage_length.size ||
        read(rest, appendage_length) != rest.size() - appendage_length.size) {
        return std::nullopt;
    }
    rest = rest.subspan(appendage_length.size);
    OptionsSeen seen;
    while (!rest.empty()) {
        const std::size_t option = option_length.size + read(rest, option_length);
        if (option < tag.end() || option > rest.size()) {
            return std::nullopt;
        }
        if (seen.count < seen.tags.size()) {
            seen.tags[seen.count] = read(rest, tag);
        }
        ++seen.count;
        rest = rest.subspan(option);
    }
    return seen;
}

// Nearly every message has no options
std::optional<OptionsSeen> read_options(std::span<const std::byte> rest) noexcept {
    if (rest.size() == appendage_length.size && read(rest, appendage_length) == 0) {
        return OptionsSeen{};
    }
    return walk_options(rest);
}

// For the messages that may end without an appendage length
std::optional<OptionsSeen> read_options_if_any(std::span<const std::byte> rest) noexcept {
    return rest.empty() ? OptionsSeen{} : read_options(rest);
}

}  // namespace

std::optional<EnterOrder> decode_enter_order(std::span<const std::byte> message) noexcept {
    namespace l = layout::enter_order;
    if (message.size() < l::bytes || read(message, l::type) != EnterOrder::type) {
        return std::nullopt;
    }
    const std::optional<OptionsSeen> options =
        read_options(message.subspan(l::appendage_length.offset));
    if (!options) {
        return std::nullopt;
    }
    return EnterOrder{
        .price = read(message, l::price),
        .user_ref_num = read(message, l::user_ref_num),
        .quantity = read(message, l::quantity),
        .options = *options,
        .side = read(message, l::side),
        .symbol = read(message, l::symbol),
        .time_in_force = read(message, l::time_in_force),
        .display = read(message, l::display),
        .capacity = read(message, l::capacity),
        .intermarket_sweep_eligibility = read(message, l::intermarket_sweep_eligibility),
        .cross_type = read(message, l::cross_type),
        .cl_ord_id = read(message, l::cl_ord_id),
    };
}

std::optional<ReplaceOrderRequest> decode_replace_order_request(
    std::span<const std::byte> message) noexcept {
    namespace l = layout::replace_order_request;
    if (message.size() < l::bytes || read(message, l::type) != ReplaceOrderRequest::type) {
        return std::nullopt;
    }
    const std::optional<OptionsSeen> options =
        read_options(message.subspan(l::appendage_length.offset));
    if (!options) {
        return std::nullopt;
    }
    return ReplaceOrderRequest{
        .price = read(message, l::price),
        .orig_user_ref_num = read(message, l::orig_user_ref_num),
        .user_ref_num = read(message, l::user_ref_num),
        .quantity = read(message, l::quantity),
        .options = *options,
        .time_in_force = read(message, l::time_in_force),
        .display = read(message, l::display),
        .intermarket_sweep_eligibility = read(message, l::intermarket_sweep_eligibility),
        .cl_ord_id = read(message, l::cl_ord_id),
    };
}

std::optional<CancelOrderRequest> decode_cancel_order_request(
    std::span<const std::byte> message) noexcept {
    namespace l = layout::cancel_order_request;
    if (message.size() < l::bytes || read(message, l::type) != CancelOrderRequest::type) {
        return std::nullopt;
    }
    const std::optional<OptionsSeen> options = read_options_if_any(message.subspan(l::bytes));
    if (!options) {
        return std::nullopt;
    }
    return CancelOrderRequest{
        .user_ref_num = read(message, l::user_ref_num),
        .quantity = read(message, l::quantity),
        .options = *options,
    };
}

std::optional<AccountQueryRequest> decode_account_query_request(
    std::span<const std::byte> message) noexcept {
    namespace l = layout::account_query_request;
    if (message.size() < l::bytes || read(message, l::type) != AccountQueryRequest::type) {
        return std::nullopt;
    }
    const std::optional<OptionsSeen> options = read_options_if_any(message.subspan(l::bytes));
    if (!options) {
        return std::nullopt;
    }
    return AccountQueryRequest{
        .options = *options,
    };
}

std::optional<SystemEvent> decode_system_event(std::span<const std::byte> message) noexcept {
    namespace l = layout::system_event;
    if (message.size() != l::bytes || read(message, l::type) != SystemEvent::type) {
        return std::nullopt;
    }
    return SystemEvent{
        .time = read(message, l::time),
        .event_code = read(message, l::event_code),
    };
}

std::optional<OrderAccepted> decode_order_accepted(std::span<const std::byte> message) noexcept {
    namespace l = layout::order_accepted;
    if (message.size() < l::bytes || read(message, l::type) != OrderAccepted::type) {
        return std::nullopt;
    }
    const std::optional<OptionsSeen> options =
        read_options(message.subspan(l::appendage_length.offset));
    if (!options) {
        return std::nullopt;
    }
    return OrderAccepted{
        .time = read(message, l::time),
        .price = read(message, l::price),
        .ref = read(message, l::ref),
        .user_ref_num = read(message, l::user_ref_num),
        .quantity = read(message, l::quantity),
        .options = *options,
        .side = read(message, l::side),
        .symbol = read(message, l::symbol),
        .time_in_force = read(message, l::time_in_force),
        .display = read(message, l::display),
        .capacity = read(message, l::capacity),
        .intermarket_sweep_eligibility = read(message, l::intermarket_sweep_eligibility),
        .cross_type = read(message, l::cross_type),
        .order_state = read(message, l::order_state),
        .cl_ord_id = read(message, l::cl_ord_id),
    };
}

std::optional<OrderReplaced> decode_order_replaced(std::span<const std::byte> message) noexcept {
    namespace l = layout::order_replaced;
    if (message.size() < l::bytes || read(message, l::type) != OrderReplaced::type) {
        return std::nullopt;
    }
    const std::optional<OptionsSeen> options =
        read_options(message.subspan(l::appendage_length.offset));
    if (!options) {
        return std::nullopt;
    }
    return OrderReplaced{
        .time = read(message, l::time),
        .price = read(message, l::price),
        .ref = read(message, l::ref),
        .orig_user_ref_num = read(message, l::orig_user_ref_num),
        .user_ref_num = read(message, l::user_ref_num),
        .quantity = read(message, l::quantity),
        .options = *options,
        .side = read(message, l::side),
        .symbol = read(message, l::symbol),
        .time_in_force = read(message, l::time_in_force),
        .display = read(message, l::display),
        .capacity = read(message, l::capacity),
        .intermarket_sweep_eligibility = read(message, l::intermarket_sweep_eligibility),
        .cross_type = read(message, l::cross_type),
        .order_state = read(message, l::order_state),
        .cl_ord_id = read(message, l::cl_ord_id),
    };
}

std::optional<OrderCanceled> decode_order_canceled(std::span<const std::byte> message) noexcept {
    namespace l = layout::order_canceled;
    if (message.size() < l::bytes || read(message, l::type) != OrderCanceled::type) {
        return std::nullopt;
    }
    const std::optional<OptionsSeen> options = read_options_if_any(message.subspan(l::bytes));
    if (!options) {
        return std::nullopt;
    }
    return OrderCanceled{
        .time = read(message, l::time),
        .user_ref_num = read(message, l::user_ref_num),
        .quantity = read(message, l::quantity),
        .options = *options,
        .reason = read(message, l::reason),
    };
}

std::optional<OrderExecuted> decode_order_executed(std::span<const std::byte> message) noexcept {
    namespace l = layout::order_executed;
    if (message.size() < l::bytes || read(message, l::type) != OrderExecuted::type) {
        return std::nullopt;
    }
    const std::optional<OptionsSeen> options =
        read_options(message.subspan(l::appendage_length.offset));
    if (!options) {
        return std::nullopt;
    }
    return OrderExecuted{
        .time = read(message, l::time),
        .price = read(message, l::price),
        .match = read(message, l::match),
        .user_ref_num = read(message, l::user_ref_num),
        .quantity = read(message, l::quantity),
        .options = *options,
        .liquidity_flag = read(message, l::liquidity_flag),
    };
}

std::optional<Rejected> decode_rejected(std::span<const std::byte> message) noexcept {
    namespace l = layout::rejected;
    if (message.size() < l::bytes || read(message, l::type) != Rejected::type) {
        return std::nullopt;
    }
    const std::optional<OptionsSeen> options = read_options_if_any(message.subspan(l::bytes));
    if (!options) {
        return std::nullopt;
    }
    return Rejected{
        .time = read(message, l::time),
        .user_ref_num = read(message, l::user_ref_num),
        .reason = read(message, l::reason),
        .options = *options,
        .cl_ord_id = read(message, l::cl_ord_id),
    };
}

std::optional<CancelReject> decode_cancel_reject(std::span<const std::byte> message) noexcept {
    namespace l = layout::cancel_reject;
    if (message.size() < l::bytes || read(message, l::type) != CancelReject::type) {
        return std::nullopt;
    }
    const std::optional<OptionsSeen> options = read_options_if_any(message.subspan(l::bytes));
    if (!options) {
        return std::nullopt;
    }
    return CancelReject{
        .time = read(message, l::time),
        .user_ref_num = read(message, l::user_ref_num),
        .options = *options,
    };
}

std::optional<AccountQueryResponse> decode_account_query_response(
    std::span<const std::byte> message) noexcept {
    namespace l = layout::account_query_response;
    if (message.size() < l::bytes || read(message, l::type) != AccountQueryResponse::type) {
        return std::nullopt;
    }
    const std::optional<OptionsSeen> options = read_options_if_any(message.subspan(l::bytes));
    if (!options) {
        return std::nullopt;
    }
    return AccountQueryResponse{
        .time = read(message, l::time),
        .next_user_ref_num = read(message, l::next_user_ref_num),
        .options = *options,
    };
}

void encode(const EnterOrder& value, std::span<std::byte, EnterOrder::bytes> out) noexcept {
    namespace l = layout::enter_order;
    DARKSTAR_ASSERT(value.options.count == 0);
    write(out, l::type, EnterOrder::type);
    write(out, l::user_ref_num, value.user_ref_num);
    write(out, l::side, value.side);
    write(out, l::quantity, value.quantity);
    write(out, l::symbol, value.symbol);
    write(out, l::price, value.price);
    write(out, l::time_in_force, value.time_in_force);
    write(out, l::display, value.display);
    write(out, l::capacity, value.capacity);
    write(out, l::intermarket_sweep_eligibility, value.intermarket_sweep_eligibility);
    write(out, l::cross_type, value.cross_type);
    write(out, l::cl_ord_id, value.cl_ord_id);
    write(out, l::appendage_length, 0);
}

void encode(const ReplaceOrderRequest& value,
            std::span<std::byte, ReplaceOrderRequest::bytes> out) noexcept {
    namespace l = layout::replace_order_request;
    DARKSTAR_ASSERT(value.options.count == 0);
    write(out, l::type, ReplaceOrderRequest::type);
    write(out, l::orig_user_ref_num, value.orig_user_ref_num);
    write(out, l::user_ref_num, value.user_ref_num);
    write(out, l::quantity, value.quantity);
    write(out, l::price, value.price);
    write(out, l::time_in_force, value.time_in_force);
    write(out, l::display, value.display);
    write(out, l::intermarket_sweep_eligibility, value.intermarket_sweep_eligibility);
    write(out, l::cl_ord_id, value.cl_ord_id);
    write(out, l::appendage_length, 0);
}

void encode(const CancelOrderRequest& value,
            std::span<std::byte, CancelOrderRequest::bytes> out) noexcept {
    namespace l = layout::cancel_order_request;
    DARKSTAR_ASSERT(value.options.count == 0);
    write(out, l::type, CancelOrderRequest::type);
    write(out, l::user_ref_num, value.user_ref_num);
    write(out, l::quantity, value.quantity);
}

void encode(const AccountQueryRequest& value,
            std::span<std::byte, AccountQueryRequest::bytes> out) noexcept {
    namespace l = layout::account_query_request;
    DARKSTAR_ASSERT(value.options.count == 0);
    write(out, l::type, AccountQueryRequest::type);
}

void encode(const SystemEvent& value, std::span<std::byte, SystemEvent::bytes> out) noexcept {
    namespace l = layout::system_event;
    write(out, l::type, SystemEvent::type);
    write(out, l::time, value.time);
    write(out, l::event_code, value.event_code);
}

void encode(const OrderAccepted& value, std::span<std::byte, OrderAccepted::bytes> out) noexcept {
    namespace l = layout::order_accepted;
    DARKSTAR_ASSERT(value.options.count == 0);
    write(out, l::type, OrderAccepted::type);
    write(out, l::time, value.time);
    write(out, l::user_ref_num, value.user_ref_num);
    write(out, l::side, value.side);
    write(out, l::quantity, value.quantity);
    write(out, l::symbol, value.symbol);
    write(out, l::price, value.price);
    write(out, l::time_in_force, value.time_in_force);
    write(out, l::display, value.display);
    write(out, l::ref, value.ref);
    write(out, l::capacity, value.capacity);
    write(out, l::intermarket_sweep_eligibility, value.intermarket_sweep_eligibility);
    write(out, l::cross_type, value.cross_type);
    write(out, l::order_state, value.order_state);
    write(out, l::cl_ord_id, value.cl_ord_id);
    write(out, l::appendage_length, 0);
}

void encode(const OrderReplaced& value, std::span<std::byte, OrderReplaced::bytes> out) noexcept {
    namespace l = layout::order_replaced;
    DARKSTAR_ASSERT(value.options.count == 0);
    write(out, l::type, OrderReplaced::type);
    write(out, l::time, value.time);
    write(out, l::orig_user_ref_num, value.orig_user_ref_num);
    write(out, l::user_ref_num, value.user_ref_num);
    write(out, l::side, value.side);
    write(out, l::quantity, value.quantity);
    write(out, l::symbol, value.symbol);
    write(out, l::price, value.price);
    write(out, l::time_in_force, value.time_in_force);
    write(out, l::display, value.display);
    write(out, l::ref, value.ref);
    write(out, l::capacity, value.capacity);
    write(out, l::intermarket_sweep_eligibility, value.intermarket_sweep_eligibility);
    write(out, l::cross_type, value.cross_type);
    write(out, l::order_state, value.order_state);
    write(out, l::cl_ord_id, value.cl_ord_id);
    write(out, l::appendage_length, 0);
}

void encode(const OrderCanceled& value, std::span<std::byte, OrderCanceled::bytes> out) noexcept {
    namespace l = layout::order_canceled;
    DARKSTAR_ASSERT(value.options.count == 0);
    write(out, l::type, OrderCanceled::type);
    write(out, l::time, value.time);
    write(out, l::user_ref_num, value.user_ref_num);
    write(out, l::quantity, value.quantity);
    write(out, l::reason, value.reason);
}

void encode(const OrderExecuted& value, std::span<std::byte, OrderExecuted::bytes> out) noexcept {
    namespace l = layout::order_executed;
    DARKSTAR_ASSERT(value.options.count == 0);
    write(out, l::type, OrderExecuted::type);
    write(out, l::time, value.time);
    write(out, l::user_ref_num, value.user_ref_num);
    write(out, l::quantity, value.quantity);
    write(out, l::price, value.price);
    write(out, l::liquidity_flag, value.liquidity_flag);
    write(out, l::match, value.match);
    write(out, l::appendage_length, 0);
}

void encode(const Rejected& value, std::span<std::byte, Rejected::bytes> out) noexcept {
    namespace l = layout::rejected;
    DARKSTAR_ASSERT(value.options.count == 0);
    write(out, l::type, Rejected::type);
    write(out, l::time, value.time);
    write(out, l::user_ref_num, value.user_ref_num);
    write(out, l::reason, value.reason);
    write(out, l::cl_ord_id, value.cl_ord_id);
}

void encode(const CancelReject& value, std::span<std::byte, CancelReject::bytes> out) noexcept {
    namespace l = layout::cancel_reject;
    DARKSTAR_ASSERT(value.options.count == 0);
    write(out, l::type, CancelReject::type);
    write(out, l::time, value.time);
    write(out, l::user_ref_num, value.user_ref_num);
}

void encode(const AccountQueryResponse& value,
            std::span<std::byte, AccountQueryResponse::bytes> out) noexcept {
    namespace l = layout::account_query_response;
    DARKSTAR_ASSERT(value.options.count == 0);
    write(out, l::type, AccountQueryResponse::type);
    write(out, l::time, value.time);
    write(out, l::next_user_ref_num, value.next_user_ref_num);
}

}  // namespace darkstar::messages::ouch
