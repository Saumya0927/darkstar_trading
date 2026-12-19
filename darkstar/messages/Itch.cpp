#include "darkstar/messages/Itch.h"

namespace darkstar::messages::itch {

std::optional<AddOrder> decode_add_order(std::span<const std::byte> message) noexcept {
    namespace l = layout::add_order;
    if (message.size() != l::bytes || read(message, l::type) != AddOrder::type) {
        return std::nullopt;
    }
    return AddOrder{
        .time = read(message, l::time),
        .ref = read(message, l::ref),
        .price = read(message, l::price),
        .shares = read(message, l::shares),
        .locate = read(message, l::locate),
        .tracking = read(message, l::tracking),
        .side = read(message, l::side),
        .stock = read(message, l::stock),
    };
}

std::optional<AddOrderMpid> decode_add_order_mpid(std::span<const std::byte> message) noexcept {
    namespace l = layout::add_order_mpid;
    if (message.size() != l::bytes || read(message, l::type) != AddOrderMpid::type) {
        return std::nullopt;
    }
    return AddOrderMpid{
        .time = read(message, l::time),
        .ref = read(message, l::ref),
        .price = read(message, l::price),
        .shares = read(message, l::shares),
        .locate = read(message, l::locate),
        .tracking = read(message, l::tracking),
        .side = read(message, l::side),
        .stock = read(message, l::stock),
        .attribution = read(message, l::attribution),
    };
}

std::optional<OrderExecuted> decode_order_executed(std::span<const std::byte> message) noexcept {
    namespace l = layout::order_executed;
    if (message.size() != l::bytes || read(message, l::type) != OrderExecuted::type) {
        return std::nullopt;
    }
    return OrderExecuted{
        .time = read(message, l::time),
        .ref = read(message, l::ref),
        .match = read(message, l::match),
        .executed_shares = read(message, l::executed_shares),
        .locate = read(message, l::locate),
        .tracking = read(message, l::tracking),
    };
}

std::optional<OrderExecutedWithPrice> decode_order_executed_with_price(
    std::span<const std::byte> message) noexcept {
    namespace l = layout::order_executed_with_price;
    if (message.size() != l::bytes ||
        read(message, l::type) != OrderExecutedWithPrice::type) {
        return std::nullopt;
    }
    return OrderExecutedWithPrice{
        .time = read(message, l::time),
        .ref = read(message, l::ref),
        .match = read(message, l::match),
        .execution_price = read(message, l::execution_price),
        .executed_shares = read(message, l::executed_shares),
        .locate = read(message, l::locate),
        .tracking = read(message, l::tracking),
        .printable = read(message, l::printable),
    };
}

std::optional<OrderCancel> decode_order_cancel(std::span<const std::byte> message) noexcept {
    namespace l = layout::order_cancel;
    if (message.size() != l::bytes || read(message, l::type) != OrderCancel::type) {
        return std::nullopt;
    }
    return OrderCancel{
        .time = read(message, l::time),
        .ref = read(message, l::ref),
        .cancelled_shares = read(message, l::cancelled_shares),
        .locate = read(message, l::locate),
        .tracking = read(message, l::tracking),
    };
}

std::optional<OrderDelete> decode_order_delete(std::span<const std::byte> message) noexcept {
    namespace l = layout::order_delete;
    if (message.size() != l::bytes || read(message, l::type) != OrderDelete::type) {
        return std::nullopt;
    }
    return OrderDelete{
        .time = read(message, l::time),
        .ref = read(message, l::ref),
        .locate = read(message, l::locate),
        .tracking = read(message, l::tracking),
    };
}

std::optional<OrderReplace> decode_order_replace(std::span<const std::byte> message) noexcept {
    namespace l = layout::order_replace;
    if (message.size() != l::bytes || read(message, l::type) != OrderReplace::type) {
        return std::nullopt;
    }
    return OrderReplace{
        .time = read(message, l::time),
        .old_ref = read(message, l::old_ref),
        .new_ref = read(message, l::new_ref),
        .price = read(message, l::price),
        .shares = read(message, l::shares),
        .locate = read(message, l::locate),
        .tracking = read(message, l::tracking),
    };
}

std::optional<Trade> decode_trade(std::span<const std::byte> message) noexcept {
    namespace l = layout::trade;
    if (message.size() != l::bytes || read(message, l::type) != Trade::type) {
        return std::nullopt;
    }
    return Trade{
        .time = read(message, l::time),
        .ref = read(message, l::ref),
        .price = read(message, l::price),
        .match = read(message, l::match),
        .shares = read(message, l::shares),
        .locate = read(message, l::locate),
        .tracking = read(message, l::tracking),
        .side = read(message, l::side),
        .stock = read(message, l::stock),
    };
}

std::optional<CrossTrade> decode_cross_trade(std::span<const std::byte> message) noexcept {
    namespace l = layout::cross_trade;
    if (message.size() != l::bytes || read(message, l::type) != CrossTrade::type) {
        return std::nullopt;
    }
    return CrossTrade{
        .time = read(message, l::time),
        .shares = read(message, l::shares),
        .cross_price = read(message, l::cross_price),
        .match = read(message, l::match),
        .locate = read(message, l::locate),
        .tracking = read(message, l::tracking),
        .stock = read(message, l::stock),
        .cross_type = read(message, l::cross_type),
    };
}

std::optional<BrokenTrade> decode_broken_trade(std::span<const std::byte> message) noexcept {
    namespace l = layout::broken_trade;
    if (message.size() != l::bytes || read(message, l::type) != BrokenTrade::type) {
        return std::nullopt;
    }
    return BrokenTrade{
        .time = read(message, l::time),
        .match = read(message, l::match),
        .locate = read(message, l::locate),
        .tracking = read(message, l::tracking),
    };
}

void encode(const AddOrder& value, std::span<std::byte, layout::add_order::bytes> out) noexcept {
    namespace l = layout::add_order;
    write(out, l::type, AddOrder::type);
    write(out, l::locate, value.locate);
    write(out, l::tracking, value.tracking);
    write(out, l::time, value.time);
    write(out, l::ref, value.ref);
    write(out, l::side, value.side);
    write(out, l::shares, value.shares);
    write(out, l::stock, value.stock);
    write(out, l::price, value.price);
}

void encode(const AddOrderMpid& value,
            std::span<std::byte, layout::add_order_mpid::bytes> out) noexcept {
    namespace l = layout::add_order_mpid;
    write(out, l::type, AddOrderMpid::type);
    write(out, l::locate, value.locate);
    write(out, l::tracking, value.tracking);
    write(out, l::time, value.time);
    write(out, l::ref, value.ref);
    write(out, l::side, value.side);
    write(out, l::shares, value.shares);
    write(out, l::stock, value.stock);
    write(out, l::price, value.price);
    write(out, l::attribution, value.attribution);
}

void encode(const OrderExecuted& value,
            std::span<std::byte, layout::order_executed::bytes> out) noexcept {
    namespace l = layout::order_executed;
    write(out, l::type, OrderExecuted::type);
    write(out, l::locate, value.locate);
    write(out, l::tracking, value.tracking);
    write(out, l::time, value.time);
    write(out, l::ref, value.ref);
    write(out, l::executed_shares, value.executed_shares);
    write(out, l::match, value.match);
}

void encode(const OrderExecutedWithPrice& value,
            std::span<std::byte, layout::order_executed_with_price::bytes> out) noexcept {
    namespace l = layout::order_executed_with_price;
    write(out, l::type, OrderExecutedWithPrice::type);
    write(out, l::locate, value.locate);
    write(out, l::tracking, value.tracking);
    write(out, l::time, value.time);
    write(out, l::ref, value.ref);
    write(out, l::executed_shares, value.executed_shares);
    write(out, l::match, value.match);
    write(out, l::printable, value.printable);
    write(out, l::execution_price, value.execution_price);
}

void encode(const OrderCancel& value,
            std::span<std::byte, layout::order_cancel::bytes> out) noexcept {
    namespace l = layout::order_cancel;
    write(out, l::type, OrderCancel::type);
    write(out, l::locate, value.locate);
    write(out, l::tracking, value.tracking);
    write(out, l::time, value.time);
    write(out, l::ref, value.ref);
    write(out, l::cancelled_shares, value.cancelled_shares);
}

void encode(const OrderDelete& value,
            std::span<std::byte, layout::order_delete::bytes> out) noexcept {
    namespace l = layout::order_delete;
    write(out, l::type, OrderDelete::type);
    write(out, l::locate, value.locate);
    write(out, l::tracking, value.tracking);
    write(out, l::time, value.time);
    write(out, l::ref, value.ref);
}

void encode(const OrderReplace& value,
            std::span<std::byte, layout::order_replace::bytes> out) noexcept {
    namespace l = layout::order_replace;
    write(out, l::type, OrderReplace::type);
    write(out, l::locate, value.locate);
    write(out, l::tracking, value.tracking);
    write(out, l::time, value.time);
    write(out, l::old_ref, value.old_ref);
    write(out, l::new_ref, value.new_ref);
    write(out, l::shares, value.shares);
    write(out, l::price, value.price);
}

void encode(const Trade& value, std::span<std::byte, layout::trade::bytes> out) noexcept {
    namespace l = layout::trade;
    write(out, l::type, Trade::type);
    write(out, l::locate, value.locate);
    write(out, l::tracking, value.tracking);
    write(out, l::time, value.time);
    write(out, l::ref, value.ref);
    write(out, l::side, value.side);
    write(out, l::shares, value.shares);
    write(out, l::stock, value.stock);
    write(out, l::price, value.price);
    write(out, l::match, value.match);
}

void encode(const CrossTrade& value,
            std::span<std::byte, layout::cross_trade::bytes> out) noexcept {
    namespace l = layout::cross_trade;
    write(out, l::type, CrossTrade::type);
    write(out, l::locate, value.locate);
    write(out, l::tracking, value.tracking);
    write(out, l::time, value.time);
    write(out, l::shares, value.shares);
    write(out, l::stock, value.stock);
    write(out, l::cross_price, value.cross_price);
    write(out, l::match, value.match);
    write(out, l::cross_type, value.cross_type);
}

void encode(const BrokenTrade& value,
            std::span<std::byte, layout::broken_trade::bytes> out) noexcept {
    namespace l = layout::broken_trade;
    write(out, l::type, BrokenTrade::type);
    write(out, l::locate, value.locate);
    write(out, l::tracking, value.tracking);
    write(out, l::time, value.time);
    write(out, l::match, value.match);
}

}  // namespace darkstar::messages::itch
