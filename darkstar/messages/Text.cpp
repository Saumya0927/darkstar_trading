#include "darkstar/messages/Text.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <concepts>
#include <cstdint>
#include <cstring>
#include <string_view>
#include <type_traits>
#include <utility>

namespace darkstar::messages {
namespace {

// Writes into the caller's buffer and remembers if anything did not fit
class Line {
public:
    explicit Line(std::span<char> out) noexcept : out_(out) {}

    void text(std::string_view s) noexcept {
        if (!fits_ || s.size() > out_.size() - used_) {
            fits_ = false;
            return;
        }
        std::memcpy(out_.data() + used_, s.data(), s.size());
        used_ += s.size();
    }

    template <std::integral I>
    void number(I value) noexcept {
        if (!fits_) {
            return;
        }
        char* const last = out_.data() + out_.size();
        const auto [end, error] = std::to_chars(out_.data() + used_, last, value);
        if (error != std::errc{}) {
            fits_ = false;
            return;
        }
        used_ = static_cast<std::size_t>(end - out_.data());
    }

    template <std::integral I>
    void field(std::string_view name, I value) noexcept {
        label(name);
        number(value);
    }

    // A one byte code prints as its character and a space or anything unprintable as \xHH
    void field(std::string_view name, char value) noexcept {
        label(name);
        character(value, false);
    }

    // A char based code goes to the character overload and a wider one prints its number
    template <class E>
        requires std::is_enum_v<E>
    void field(std::string_view name, E value) noexcept {
        field(name, std::to_underlying(value));
    }

    void field(std::string_view name, Price value) noexcept { field(name, value.value); }
    void field(std::string_view name, Price8 value) noexcept { field(name, value.value); }
    void field(std::string_view name, DayNanos value) noexcept { field(name, value.value); }

    // Spaces stay, since they pad the text inside its quotes
    template <std::size_t N>
    void field(std::string_view name, const std::array<char, N>& value) noexcept {
        label(name);
        text("\"");
        for (const char c : value) {
            character(c, true);
        }
        text("\"");
    }

    std::size_t length() const noexcept { return fits_ ? used_ : 0; }

private:
    void label(std::string_view name) noexcept {
        text(" ");
        text(name);
        text("=");
    }

    // A quote or backslash would end or confuse the quoting, and other bytes the line
    void character(char c, bool space_is_plain) noexcept {
        const auto byte = static_cast<unsigned char>(c);
        const bool plain = byte > ' ' && byte < 0x7F && c != '"' && c != '\\';
        if (plain || (space_is_plain && c == ' ')) {
            text(std::string_view(&c, 1));
            return;
        }
        constexpr std::string_view digits = "0123456789ABCDEF";
        const std::array<char, 4> escaped{'\\', 'x', digits[byte >> 4], digits[byte & 0xF]};
        text(std::string_view(escaped.data(), escaped.size()));
    }

    std::span<char> out_;
    std::size_t used_ = 0;
    bool fits_ = true;
};

// The three fields every ITCH message starts with, after its type
template <class M>
Line start(std::span<char> out, std::string_view name, const M& message) noexcept {
    Line line(out);
    line.text(name);
    line.field("locate", message.locate);
    line.field("tracking", message.tracking);
    line.field("time", message.time);
    return line;
}

}  // namespace
}  // namespace darkstar::messages

namespace darkstar::messages::itch {

std::size_t render(const AddOrder& value, std::span<char> out) noexcept {
    Line line = start(out, "AddOrder", value);
    line.field("ref", value.ref);
    line.field("side", value.side);
    line.field("shares", value.shares);
    line.field("stock", value.stock);
    line.field("price", value.price);
    return line.length();
}

std::size_t render(const AddOrderMpid& value, std::span<char> out) noexcept {
    Line line = start(out, "AddOrderMpid", value);
    line.field("ref", value.ref);
    line.field("side", value.side);
    line.field("shares", value.shares);
    line.field("stock", value.stock);
    line.field("price", value.price);
    line.field("attribution", value.attribution);
    return line.length();
}

std::size_t render(const OrderExecuted& value, std::span<char> out) noexcept {
    Line line = start(out, "OrderExecuted", value);
    line.field("ref", value.ref);
    line.field("executed_shares", value.executed_shares);
    line.field("match", value.match);
    return line.length();
}

std::size_t render(const OrderExecutedWithPrice& value, std::span<char> out) noexcept {
    Line line = start(out, "OrderExecutedWithPrice", value);
    line.field("ref", value.ref);
    line.field("executed_shares", value.executed_shares);
    line.field("match", value.match);
    line.field("printable", value.printable);
    line.field("execution_price", value.execution_price);
    return line.length();
}

std::size_t render(const OrderCancel& value, std::span<char> out) noexcept {
    Line line = start(out, "OrderCancel", value);
    line.field("ref", value.ref);
    line.field("cancelled_shares", value.cancelled_shares);
    return line.length();
}

std::size_t render(const OrderDelete& value, std::span<char> out) noexcept {
    Line line = start(out, "OrderDelete", value);
    line.field("ref", value.ref);
    return line.length();
}

std::size_t render(const OrderReplace& value, std::span<char> out) noexcept {
    Line line = start(out, "OrderReplace", value);
    line.field("old_ref", value.old_ref);
    line.field("new_ref", value.new_ref);
    line.field("shares", value.shares);
    line.field("price", value.price);
    return line.length();
}

std::size_t render(const Trade& value, std::span<char> out) noexcept {
    Line line = start(out, "Trade", value);
    line.field("ref", value.ref);
    line.field("side", value.side);
    line.field("shares", value.shares);
    line.field("stock", value.stock);
    line.field("price", value.price);
    line.field("match", value.match);
    return line.length();
}

std::size_t render(const CrossTrade& value, std::span<char> out) noexcept {
    Line line = start(out, "CrossTrade", value);
    line.field("shares", value.shares);
    line.field("stock", value.stock);
    line.field("cross_price", value.cross_price);
    line.field("match", value.match);
    line.field("cross_type", value.cross_type);
    return line.length();
}

std::size_t render(const BrokenTrade& value, std::span<char> out) noexcept {
    Line line = start(out, "BrokenTrade", value);
    line.field("match", value.match);
    return line.length();
}

std::size_t render(const SystemEvent& value, std::span<char> out) noexcept {
    Line line = start(out, "SystemEvent", value);
    line.field("event_code", value.event_code);
    return line.length();
}

std::size_t render(const StockDirectory& value, std::span<char> out) noexcept {
    Line line = start(out, "StockDirectory", value);
    line.field("stock", value.stock);
    line.field("market_category", value.market_category);
    line.field("financial_status_indicator", value.financial_status_indicator);
    line.field("round_lot_size", value.round_lot_size);
    line.field("round_lots_only", value.round_lots_only);
    line.field("issue_classification", value.issue_classification);
    line.field("issue_sub_type", value.issue_sub_type);
    line.field("authenticity", value.authenticity);
    line.field("short_sale_threshold_indicator", value.short_sale_threshold_indicator);
    line.field("ipo_flag", value.ipo_flag);
    line.field("luld_reference_price_tier", value.luld_reference_price_tier);
    line.field("etp_flag", value.etp_flag);
    line.field("etp_leverage_factor", value.etp_leverage_factor);
    line.field("inverse_indicator", value.inverse_indicator);
    return line.length();
}

std::size_t render(const StockTradingAction& value, std::span<char> out) noexcept {
    Line line = start(out, "StockTradingAction", value);
    line.field("stock", value.stock);
    line.field("trading_state", value.trading_state);
    line.field("reserved", value.reserved);
    line.field("reason", value.reason);
    return line.length();
}

std::size_t render(const RegShoRestriction& value, std::span<char> out) noexcept {
    Line line = start(out, "RegShoRestriction", value);
    line.field("stock", value.stock);
    line.field("reg_sho_action", value.reg_sho_action);
    return line.length();
}

std::size_t render(const MarketParticipantPosition& value, std::span<char> out) noexcept {
    Line line = start(out, "MarketParticipantPosition", value);
    line.field("mpid", value.mpid);
    line.field("stock", value.stock);
    line.field("primary_market_maker", value.primary_market_maker);
    line.field("market_maker_mode", value.market_maker_mode);
    line.field("market_participant_state", value.market_participant_state);
    return line.length();
}

std::size_t render(const MwcbDeclineLevel& value, std::span<char> out) noexcept {
    Line line = start(out, "MwcbDeclineLevel", value);
    line.field("level_1", value.level_1);
    line.field("level_2", value.level_2);
    line.field("level_3", value.level_3);
    return line.length();
}

std::size_t render(const MwcbStatus& value, std::span<char> out) noexcept {
    Line line = start(out, "MwcbStatus", value);
    line.field("breached_level", value.breached_level);
    return line.length();
}

std::size_t render(const IpoQuotingPeriodUpdate& value, std::span<char> out) noexcept {
    Line line = start(out, "IpoQuotingPeriodUpdate", value);
    line.field("stock", value.stock);
    line.field("ipo_quotation_release_time", value.ipo_quotation_release_time);
    line.field("ipo_quotation_release_qualifier", value.ipo_quotation_release_qualifier);
    line.field("ipo_price", value.ipo_price);
    return line.length();
}

std::size_t render(const LuldAuctionCollar& value, std::span<char> out) noexcept {
    Line line = start(out, "LuldAuctionCollar", value);
    line.field("stock", value.stock);
    line.field("auction_collar_reference_price", value.auction_collar_reference_price);
    line.field("upper_auction_collar_price", value.upper_auction_collar_price);
    line.field("lower_auction_collar_price", value.lower_auction_collar_price);
    line.field("auction_collar_extension", value.auction_collar_extension);
    return line.length();
}

std::size_t render(const OperationalHalt& value, std::span<char> out) noexcept {
    Line line = start(out, "OperationalHalt", value);
    line.field("stock", value.stock);
    line.field("market_code", value.market_code);
    line.field("operational_halt_action", value.operational_halt_action);
    return line.length();
}

std::size_t render(const NetOrderImbalance& value, std::span<char> out) noexcept {
    Line line = start(out, "NetOrderImbalance", value);
    line.field("paired_shares", value.paired_shares);
    line.field("imbalance_shares", value.imbalance_shares);
    line.field("imbalance_direction", value.imbalance_direction);
    line.field("stock", value.stock);
    line.field("far_price", value.far_price);
    line.field("near_price", value.near_price);
    line.field("current_reference_price", value.current_reference_price);
    line.field("cross_type", value.cross_type);
    line.field("price_variation_indicator", value.price_variation_indicator);
    return line.length();
}

std::size_t render(const RetailPriceImprovement& value, std::span<char> out) noexcept {
    Line line = start(out, "RetailPriceImprovement", value);
    line.field("stock", value.stock);
    line.field("interest_flag", value.interest_flag);
    return line.length();
}

std::size_t render(const DirectListingPriceDiscovery& value, std::span<char> out) noexcept {
    Line line = start(out, "DirectListingPriceDiscovery", value);
    line.field("stock", value.stock);
    line.field("open_eligibility_status", value.open_eligibility_status);
    line.field("minimum_allowable_price", value.minimum_allowable_price);
    line.field("maximum_allowable_price", value.maximum_allowable_price);
    line.field("near_execution_price", value.near_execution_price);
    line.field("near_execution_time", value.near_execution_time);
    line.field("lower_price_range_collar", value.lower_price_range_collar);
    line.field("upper_price_range_collar", value.upper_price_range_collar);
    return line.length();
}

}  // namespace darkstar::messages::itch

namespace darkstar::messages::mold {

std::size_t render(const DownstreamHeader& value, std::span<char> out) noexcept {
    Line line(out);
    line.text("DownstreamHeader");
    line.field("session", value.session);
    line.field("sequence", value.sequence);
    line.field("count", value.count);
    return line.length();
}

std::size_t render(const RequestPacket& value, std::span<char> out) noexcept {
    Line line(out);
    line.text("RequestPacket");
    line.field("session", value.session);
    line.field("sequence", value.sequence);
    line.field("count", value.count);
    return line.length();
}

}  // namespace darkstar::messages::mold

namespace darkstar::messages::soup {

std::size_t render(const SoupPacket& value, std::span<char> out) noexcept {
    Line line(out);
    line.text("SoupPacket");
    line.field("type", value.type);
    line.field("payload_bytes", value.payload.size());
    return line.length();
}

std::size_t render(const LoginRequest& value, std::span<char> out) noexcept {
    Line line(out);
    line.text("LoginRequest");
    line.field("username", value.username);
    line.text(" password=hidden");
    line.field("session", value.session);
    line.field("next_sequence", value.next_sequence);
    return line.length();
}

std::size_t render(const LoginAccepted& value, std::span<char> out) noexcept {
    Line line(out);
    line.text("LoginAccepted");
    line.field("session", value.session);
    line.field("next_sequence", value.next_sequence);
    return line.length();
}

std::size_t render(const LoginRejected& value, std::span<char> out) noexcept {
    Line line(out);
    line.text("LoginRejected");
    line.field("reason", value.reason);
    return line.length();
}

}  // namespace darkstar::messages::soup

namespace darkstar::messages::ouch {
namespace {

// The count, then the tags the decoder kept
void options(Line& line, const OptionsSeen& seen) noexcept {
    line.field("options", seen.count);
    std::string_view separator = " tags=";
    for (std::size_t i = 0; i < std::min<std::size_t>(seen.count, seen.tags.size()); ++i) {
        line.text(separator);
        line.number(seen.tags[i]);
        separator = ",";
    }
}

}  // namespace

std::size_t render(const EnterOrder& value, std::span<char> out) noexcept {
    Line line(out);
    line.text("EnterOrder");
    line.field("user_ref_num", value.user_ref_num);
    line.field("side", value.side);
    line.field("quantity", value.quantity);
    line.field("symbol", value.symbol);
    line.field("price", value.price);
    line.field("time_in_force", value.time_in_force);
    line.field("display", value.display);
    line.field("capacity", value.capacity);
    line.field("intermarket_sweep_eligibility", value.intermarket_sweep_eligibility);
    line.field("cross_type", value.cross_type);
    line.field("cl_ord_id", value.cl_ord_id);
    options(line, value.options);
    return line.length();
}

std::size_t render(const ReplaceOrderRequest& value, std::span<char> out) noexcept {
    Line line(out);
    line.text("ReplaceOrderRequest");
    line.field("orig_user_ref_num", value.orig_user_ref_num);
    line.field("user_ref_num", value.user_ref_num);
    line.field("quantity", value.quantity);
    line.field("price", value.price);
    line.field("time_in_force", value.time_in_force);
    line.field("display", value.display);
    line.field("intermarket_sweep_eligibility", value.intermarket_sweep_eligibility);
    line.field("cl_ord_id", value.cl_ord_id);
    options(line, value.options);
    return line.length();
}

std::size_t render(const CancelOrderRequest& value, std::span<char> out) noexcept {
    Line line(out);
    line.text("CancelOrderRequest");
    line.field("user_ref_num", value.user_ref_num);
    line.field("quantity", value.quantity);
    options(line, value.options);
    return line.length();
}

std::size_t render(const AccountQueryRequest& value, std::span<char> out) noexcept {
    Line line(out);
    line.text("AccountQueryRequest");
    options(line, value.options);
    return line.length();
}

std::size_t render(const SystemEvent& value, std::span<char> out) noexcept {
    Line line(out);
    line.text("SystemEvent");
    line.field("time", value.time);
    line.field("event_code", value.event_code);
    return line.length();
}

std::size_t render(const OrderAccepted& value, std::span<char> out) noexcept {
    Line line(out);
    line.text("OrderAccepted");
    line.field("time", value.time);
    line.field("user_ref_num", value.user_ref_num);
    line.field("side", value.side);
    line.field("quantity", value.quantity);
    line.field("symbol", value.symbol);
    line.field("price", value.price);
    line.field("time_in_force", value.time_in_force);
    line.field("display", value.display);
    line.field("ref", value.ref);
    line.field("capacity", value.capacity);
    line.field("intermarket_sweep_eligibility", value.intermarket_sweep_eligibility);
    line.field("cross_type", value.cross_type);
    line.field("order_state", value.order_state);
    line.field("cl_ord_id", value.cl_ord_id);
    options(line, value.options);
    return line.length();
}

std::size_t render(const OrderReplaced& value, std::span<char> out) noexcept {
    Line line(out);
    line.text("OrderReplaced");
    line.field("time", value.time);
    line.field("orig_user_ref_num", value.orig_user_ref_num);
    line.field("user_ref_num", value.user_ref_num);
    line.field("side", value.side);
    line.field("quantity", value.quantity);
    line.field("symbol", value.symbol);
    line.field("price", value.price);
    line.field("time_in_force", value.time_in_force);
    line.field("display", value.display);
    line.field("ref", value.ref);
    line.field("capacity", value.capacity);
    line.field("intermarket_sweep_eligibility", value.intermarket_sweep_eligibility);
    line.field("cross_type", value.cross_type);
    line.field("order_state", value.order_state);
    line.field("cl_ord_id", value.cl_ord_id);
    options(line, value.options);
    return line.length();
}

std::size_t render(const OrderCanceled& value, std::span<char> out) noexcept {
    Line line(out);
    line.text("OrderCanceled");
    line.field("time", value.time);
    line.field("user_ref_num", value.user_ref_num);
    line.field("quantity", value.quantity);
    line.field("reason", value.reason);
    options(line, value.options);
    return line.length();
}

std::size_t render(const OrderExecuted& value, std::span<char> out) noexcept {
    Line line(out);
    line.text("OrderExecuted");
    line.field("time", value.time);
    line.field("user_ref_num", value.user_ref_num);
    line.field("quantity", value.quantity);
    line.field("price", value.price);
    line.field("liquidity_flag", value.liquidity_flag);
    line.field("match", value.match);
    options(line, value.options);
    return line.length();
}

std::size_t render(const Rejected& value, std::span<char> out) noexcept {
    Line line(out);
    line.text("Rejected");
    line.field("time", value.time);
    line.field("user_ref_num", value.user_ref_num);
    line.field("reason", value.reason);
    line.field("cl_ord_id", value.cl_ord_id);
    options(line, value.options);
    return line.length();
}

std::size_t render(const CancelReject& value, std::span<char> out) noexcept {
    Line line(out);
    line.text("CancelReject");
    line.field("time", value.time);
    line.field("user_ref_num", value.user_ref_num);
    options(line, value.options);
    return line.length();
}

std::size_t render(const AccountQueryResponse& value, std::span<char> out) noexcept {
    Line line(out);
    line.text("AccountQueryResponse");
    line.field("time", value.time);
    line.field("next_user_ref_num", value.next_user_ref_num);
    options(line, value.options);
    return line.length();
}

}  // namespace darkstar::messages::ouch
