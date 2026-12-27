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

std::optional<SystemEvent> decode_system_event(std::span<const std::byte> message) noexcept {
    namespace l = layout::system_event;
    if (message.size() != l::bytes || read(message, l::type) != SystemEvent::type) {
        return std::nullopt;
    }
    return SystemEvent{
        .time = read(message, l::time),
        .locate = read(message, l::locate),
        .tracking = read(message, l::tracking),
        .event_code = read(message, l::event_code),
    };
}

std::optional<StockDirectory> decode_stock_directory(std::span<const std::byte> message) noexcept {
    namespace l = layout::stock_directory;
    if (message.size() != l::bytes || read(message, l::type) != StockDirectory::type) {
        return std::nullopt;
    }
    return StockDirectory{
        .time = read(message, l::time),
        .round_lot_size = read(message, l::round_lot_size),
        .etp_leverage_factor = read(message, l::etp_leverage_factor),
        .locate = read(message, l::locate),
        .tracking = read(message, l::tracking),
        .stock = read(message, l::stock),
        .market_category = read(message, l::market_category),
        .financial_status_indicator = read(message, l::financial_status_indicator),
        .round_lots_only = read(message, l::round_lots_only),
        .issue_classification = read(message, l::issue_classification),
        .issue_sub_type = read(message, l::issue_sub_type),
        .authenticity = read(message, l::authenticity),
        .short_sale_threshold_indicator = read(message, l::short_sale_threshold_indicator),
        .ipo_flag = read(message, l::ipo_flag),
        .luld_reference_price_tier = read(message, l::luld_reference_price_tier),
        .etp_flag = read(message, l::etp_flag),
        .inverse_indicator = read(message, l::inverse_indicator),
    };
}

std::optional<StockTradingAction> decode_stock_trading_action(
    std::span<const std::byte> message) noexcept {
    namespace l = layout::stock_trading_action;
    if (message.size() != l::bytes || read(message, l::type) != StockTradingAction::type) {
        return std::nullopt;
    }
    return StockTradingAction{
        .time = read(message, l::time),
        .locate = read(message, l::locate),
        .tracking = read(message, l::tracking),
        .stock = read(message, l::stock),
        .trading_state = read(message, l::trading_state),
        .reserved = read(message, l::reserved),
        .reason = read(message, l::reason),
    };
}

std::optional<RegShoRestriction> decode_reg_sho_restriction(
    std::span<const std::byte> message) noexcept {
    namespace l = layout::reg_sho_restriction;
    if (message.size() != l::bytes || read(message, l::type) != RegShoRestriction::type) {
        return std::nullopt;
    }
    return RegShoRestriction{
        .time = read(message, l::time),
        .locate = read(message, l::locate),
        .tracking = read(message, l::tracking),
        .stock = read(message, l::stock),
        .reg_sho_action = read(message, l::reg_sho_action),
    };
}

std::optional<MarketParticipantPosition> decode_market_participant_position(
    std::span<const std::byte> message) noexcept {
    namespace l = layout::market_participant_position;
    if (message.size() != l::bytes || read(message, l::type) != MarketParticipantPosition::type) {
        return std::nullopt;
    }
    return MarketParticipantPosition{
        .time = read(message, l::time),
        .locate = read(message, l::locate),
        .tracking = read(message, l::tracking),
        .mpid = read(message, l::mpid),
        .stock = read(message, l::stock),
        .primary_market_maker = read(message, l::primary_market_maker),
        .market_maker_mode = read(message, l::market_maker_mode),
        .market_participant_state = read(message, l::market_participant_state),
    };
}

std::optional<MwcbDeclineLevel> decode_mwcb_decline_level(
    std::span<const std::byte> message) noexcept {
    namespace l = layout::mwcb_decline_level;
    if (message.size() != l::bytes || read(message, l::type) != MwcbDeclineLevel::type) {
        return std::nullopt;
    }
    return MwcbDeclineLevel{
        .time = read(message, l::time),
        .level_1 = read(message, l::level_1),
        .level_2 = read(message, l::level_2),
        .level_3 = read(message, l::level_3),
        .locate = read(message, l::locate),
        .tracking = read(message, l::tracking),
    };
}

std::optional<MwcbStatus> decode_mwcb_status(std::span<const std::byte> message) noexcept {
    namespace l = layout::mwcb_status;
    if (message.size() != l::bytes || read(message, l::type) != MwcbStatus::type) {
        return std::nullopt;
    }
    return MwcbStatus{
        .time = read(message, l::time),
        .locate = read(message, l::locate),
        .tracking = read(message, l::tracking),
        .breached_level = read(message, l::breached_level),
    };
}

std::optional<IpoQuotingPeriodUpdate> decode_ipo_quoting_period_update(
    std::span<const std::byte> message) noexcept {
    namespace l = layout::ipo_quoting_period_update;
    if (message.size() != l::bytes || read(message, l::type) != IpoQuotingPeriodUpdate::type) {
        return std::nullopt;
    }
    return IpoQuotingPeriodUpdate{
        .time = read(message, l::time),
        .ipo_price = read(message, l::ipo_price),
        .ipo_quotation_release_time = read(message, l::ipo_quotation_release_time),
        .locate = read(message, l::locate),
        .tracking = read(message, l::tracking),
        .stock = read(message, l::stock),
        .ipo_quotation_release_qualifier = read(message, l::ipo_quotation_release_qualifier),
    };
}

std::optional<LuldAuctionCollar> decode_luld_auction_collar(
    std::span<const std::byte> message) noexcept {
    namespace l = layout::luld_auction_collar;
    if (message.size() != l::bytes || read(message, l::type) != LuldAuctionCollar::type) {
        return std::nullopt;
    }
    return LuldAuctionCollar{
        .time = read(message, l::time),
        .auction_collar_reference_price = read(message, l::auction_collar_reference_price),
        .upper_auction_collar_price = read(message, l::upper_auction_collar_price),
        .lower_auction_collar_price = read(message, l::lower_auction_collar_price),
        .auction_collar_extension = read(message, l::auction_collar_extension),
        .locate = read(message, l::locate),
        .tracking = read(message, l::tracking),
        .stock = read(message, l::stock),
    };
}

std::optional<OperationalHalt> decode_operational_halt(
    std::span<const std::byte> message) noexcept {
    namespace l = layout::operational_halt;
    if (message.size() != l::bytes || read(message, l::type) != OperationalHalt::type) {
        return std::nullopt;
    }
    return OperationalHalt{
        .time = read(message, l::time),
        .locate = read(message, l::locate),
        .tracking = read(message, l::tracking),
        .stock = read(message, l::stock),
        .market_code = read(message, l::market_code),
        .operational_halt_action = read(message, l::operational_halt_action),
    };
}

std::optional<NetOrderImbalance> decode_net_order_imbalance(
    std::span<const std::byte> message) noexcept {
    namespace l = layout::net_order_imbalance;
    if (message.size() != l::bytes || read(message, l::type) != NetOrderImbalance::type) {
        return std::nullopt;
    }
    return NetOrderImbalance{
        .time = read(message, l::time),
        .paired_shares = read(message, l::paired_shares),
        .imbalance_shares = read(message, l::imbalance_shares),
        .far_price = read(message, l::far_price),
        .near_price = read(message, l::near_price),
        .current_reference_price = read(message, l::current_reference_price),
        .locate = read(message, l::locate),
        .tracking = read(message, l::tracking),
        .imbalance_direction = read(message, l::imbalance_direction),
        .stock = read(message, l::stock),
        .cross_type = read(message, l::cross_type),
        .price_variation_indicator = read(message, l::price_variation_indicator),
    };
}

std::optional<RetailPriceImprovement> decode_retail_price_improvement(
    std::span<const std::byte> message) noexcept {
    namespace l = layout::retail_price_improvement;
    if (message.size() != l::bytes || read(message, l::type) != RetailPriceImprovement::type) {
        return std::nullopt;
    }
    return RetailPriceImprovement{
        .time = read(message, l::time),
        .locate = read(message, l::locate),
        .tracking = read(message, l::tracking),
        .stock = read(message, l::stock),
        .interest_flag = read(message, l::interest_flag),
    };
}

std::optional<DirectListingPriceDiscovery> decode_direct_listing_price_discovery(
    std::span<const std::byte> message) noexcept {
    namespace l = layout::direct_listing_price_discovery;
    if (message.size() != l::bytes || read(message, l::type) != DirectListingPriceDiscovery::type) {
        return std::nullopt;
    }
    return DirectListingPriceDiscovery{
        .time = read(message, l::time),
        .minimum_allowable_price = read(message, l::minimum_allowable_price),
        .maximum_allowable_price = read(message, l::maximum_allowable_price),
        .near_execution_price = read(message, l::near_execution_price),
        .near_execution_time = read(message, l::near_execution_time),
        .lower_price_range_collar = read(message, l::lower_price_range_collar),
        .upper_price_range_collar = read(message, l::upper_price_range_collar),
        .locate = read(message, l::locate),
        .tracking = read(message, l::tracking),
        .stock = read(message, l::stock),
        .open_eligibility_status = read(message, l::open_eligibility_status),
    };
}

void encode(const SystemEvent& value,
            std::span<std::byte, layout::system_event::bytes> out) noexcept {
    namespace l = layout::system_event;
    write(out, l::type, SystemEvent::type);
    write(out, l::locate, value.locate);
    write(out, l::tracking, value.tracking);
    write(out, l::time, value.time);
    write(out, l::event_code, value.event_code);
}

void encode(const StockDirectory& value,
            std::span<std::byte, layout::stock_directory::bytes> out) noexcept {
    namespace l = layout::stock_directory;
    write(out, l::type, StockDirectory::type);
    write(out, l::locate, value.locate);
    write(out, l::tracking, value.tracking);
    write(out, l::time, value.time);
    write(out, l::stock, value.stock);
    write(out, l::market_category, value.market_category);
    write(out, l::financial_status_indicator, value.financial_status_indicator);
    write(out, l::round_lot_size, value.round_lot_size);
    write(out, l::round_lots_only, value.round_lots_only);
    write(out, l::issue_classification, value.issue_classification);
    write(out, l::issue_sub_type, value.issue_sub_type);
    write(out, l::authenticity, value.authenticity);
    write(out, l::short_sale_threshold_indicator, value.short_sale_threshold_indicator);
    write(out, l::ipo_flag, value.ipo_flag);
    write(out, l::luld_reference_price_tier, value.luld_reference_price_tier);
    write(out, l::etp_flag, value.etp_flag);
    write(out, l::etp_leverage_factor, value.etp_leverage_factor);
    write(out, l::inverse_indicator, value.inverse_indicator);
}

void encode(const StockTradingAction& value,
            std::span<std::byte, layout::stock_trading_action::bytes> out) noexcept {
    namespace l = layout::stock_trading_action;
    write(out, l::type, StockTradingAction::type);
    write(out, l::locate, value.locate);
    write(out, l::tracking, value.tracking);
    write(out, l::time, value.time);
    write(out, l::stock, value.stock);
    write(out, l::trading_state, value.trading_state);
    write(out, l::reserved, value.reserved);
    write(out, l::reason, value.reason);
}

void encode(const RegShoRestriction& value,
            std::span<std::byte, layout::reg_sho_restriction::bytes> out) noexcept {
    namespace l = layout::reg_sho_restriction;
    write(out, l::type, RegShoRestriction::type);
    write(out, l::locate, value.locate);
    write(out, l::tracking, value.tracking);
    write(out, l::time, value.time);
    write(out, l::stock, value.stock);
    write(out, l::reg_sho_action, value.reg_sho_action);
}

void encode(const MarketParticipantPosition& value,
            std::span<std::byte, layout::market_participant_position::bytes> out) noexcept {
    namespace l = layout::market_participant_position;
    write(out, l::type, MarketParticipantPosition::type);
    write(out, l::locate, value.locate);
    write(out, l::tracking, value.tracking);
    write(out, l::time, value.time);
    write(out, l::mpid, value.mpid);
    write(out, l::stock, value.stock);
    write(out, l::primary_market_maker, value.primary_market_maker);
    write(out, l::market_maker_mode, value.market_maker_mode);
    write(out, l::market_participant_state, value.market_participant_state);
}

void encode(const MwcbDeclineLevel& value,
            std::span<std::byte, layout::mwcb_decline_level::bytes> out) noexcept {
    namespace l = layout::mwcb_decline_level;
    write(out, l::type, MwcbDeclineLevel::type);
    write(out, l::locate, value.locate);
    write(out, l::tracking, value.tracking);
    write(out, l::time, value.time);
    write(out, l::level_1, value.level_1);
    write(out, l::level_2, value.level_2);
    write(out, l::level_3, value.level_3);
}

void encode(const MwcbStatus& value,
            std::span<std::byte, layout::mwcb_status::bytes> out) noexcept {
    namespace l = layout::mwcb_status;
    write(out, l::type, MwcbStatus::type);
    write(out, l::locate, value.locate);
    write(out, l::tracking, value.tracking);
    write(out, l::time, value.time);
    write(out, l::breached_level, value.breached_level);
}

void encode(const IpoQuotingPeriodUpdate& value,
            std::span<std::byte, layout::ipo_quoting_period_update::bytes> out) noexcept {
    namespace l = layout::ipo_quoting_period_update;
    write(out, l::type, IpoQuotingPeriodUpdate::type);
    write(out, l::locate, value.locate);
    write(out, l::tracking, value.tracking);
    write(out, l::time, value.time);
    write(out, l::stock, value.stock);
    write(out, l::ipo_quotation_release_time, value.ipo_quotation_release_time);
    write(out, l::ipo_quotation_release_qualifier, value.ipo_quotation_release_qualifier);
    write(out, l::ipo_price, value.ipo_price);
}

void encode(const LuldAuctionCollar& value,
            std::span<std::byte, layout::luld_auction_collar::bytes> out) noexcept {
    namespace l = layout::luld_auction_collar;
    write(out, l::type, LuldAuctionCollar::type);
    write(out, l::locate, value.locate);
    write(out, l::tracking, value.tracking);
    write(out, l::time, value.time);
    write(out, l::stock, value.stock);
    write(out, l::auction_collar_reference_price, value.auction_collar_reference_price);
    write(out, l::upper_auction_collar_price, value.upper_auction_collar_price);
    write(out, l::lower_auction_collar_price, value.lower_auction_collar_price);
    write(out, l::auction_collar_extension, value.auction_collar_extension);
}

void encode(const OperationalHalt& value,
            std::span<std::byte, layout::operational_halt::bytes> out) noexcept {
    namespace l = layout::operational_halt;
    write(out, l::type, OperationalHalt::type);
    write(out, l::locate, value.locate);
    write(out, l::tracking, value.tracking);
    write(out, l::time, value.time);
    write(out, l::stock, value.stock);
    write(out, l::market_code, value.market_code);
    write(out, l::operational_halt_action, value.operational_halt_action);
}

void encode(const NetOrderImbalance& value,
            std::span<std::byte, layout::net_order_imbalance::bytes> out) noexcept {
    namespace l = layout::net_order_imbalance;
    write(out, l::type, NetOrderImbalance::type);
    write(out, l::locate, value.locate);
    write(out, l::tracking, value.tracking);
    write(out, l::time, value.time);
    write(out, l::paired_shares, value.paired_shares);
    write(out, l::imbalance_shares, value.imbalance_shares);
    write(out, l::imbalance_direction, value.imbalance_direction);
    write(out, l::stock, value.stock);
    write(out, l::far_price, value.far_price);
    write(out, l::near_price, value.near_price);
    write(out, l::current_reference_price, value.current_reference_price);
    write(out, l::cross_type, value.cross_type);
    write(out, l::price_variation_indicator, value.price_variation_indicator);
}

void encode(const RetailPriceImprovement& value,
            std::span<std::byte, layout::retail_price_improvement::bytes> out) noexcept {
    namespace l = layout::retail_price_improvement;
    write(out, l::type, RetailPriceImprovement::type);
    write(out, l::locate, value.locate);
    write(out, l::tracking, value.tracking);
    write(out, l::time, value.time);
    write(out, l::stock, value.stock);
    write(out, l::interest_flag, value.interest_flag);
}

void encode(const DirectListingPriceDiscovery& value,
            std::span<std::byte, layout::direct_listing_price_discovery::bytes> out) noexcept {
    namespace l = layout::direct_listing_price_discovery;
    write(out, l::type, DirectListingPriceDiscovery::type);
    write(out, l::locate, value.locate);
    write(out, l::tracking, value.tracking);
    write(out, l::time, value.time);
    write(out, l::stock, value.stock);
    write(out, l::open_eligibility_status, value.open_eligibility_status);
    write(out, l::minimum_allowable_price, value.minimum_allowable_price);
    write(out, l::maximum_allowable_price, value.maximum_allowable_price);
    write(out, l::near_execution_price, value.near_execution_price);
    write(out, l::near_execution_time, value.near_execution_time);
    write(out, l::lower_price_range_collar, value.lower_price_range_collar);
    write(out, l::upper_price_range_collar, value.upper_price_range_collar);
}

}  // namespace darkstar::messages::itch
