#pragma once

#include "darkstar/messages/Fields.h"
#include "darkstar/messages/Types.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace darkstar::messages::itch {

// The first byte of every ITCH message
enum class ItchType : char {
    system_event = 'S',
    stock_directory = 'R',
    stock_trading_action = 'H',
    reg_sho_restriction = 'Y',
    market_participant_position = 'L',
    mwcb_decline_level = 'V',
    mwcb_status = 'W',
    ipo_quoting_period_update = 'K',
    luld_auction_collar = 'J',
    operational_halt = 'h',
    add_order = 'A',
    add_order_mpid = 'F',
    order_executed = 'E',
    order_executed_with_price = 'C',
    order_cancel = 'X',
    order_delete = 'D',
    order_replace = 'U',
    trade = 'P',
    cross_trade = 'Q',
    broken_trade = 'B',
    net_order_imbalance = 'I',
    retail_price_improvement = 'N',
    direct_listing_price_discovery = 'O',
};

[[nodiscard]] constexpr bool is_defined(ItchType type) noexcept {
    switch (type) {
    case ItchType::system_event:
    case ItchType::stock_directory:
    case ItchType::stock_trading_action:
    case ItchType::reg_sho_restriction:
    case ItchType::market_participant_position:
    case ItchType::mwcb_decline_level:
    case ItchType::mwcb_status:
    case ItchType::ipo_quoting_period_update:
    case ItchType::luld_auction_collar:
    case ItchType::operational_halt:
    case ItchType::add_order:
    case ItchType::add_order_mpid:
    case ItchType::order_executed:
    case ItchType::order_executed_with_price:
    case ItchType::order_cancel:
    case ItchType::order_delete:
    case ItchType::order_replace:
    case ItchType::trade:
    case ItchType::cross_trade:
    case ItchType::broken_trade:
    case ItchType::net_order_imbalance:
    case ItchType::retail_price_improvement:
    case ItchType::direct_listing_price_discovery:
        return true;
    }
    return false;
}

enum class Side : char { buy = 'B', sell = 'S' };

[[nodiscard]] constexpr bool is_defined(Side side) noexcept {
    return side == Side::buy || side == Side::sell;
}

// Whether an execution counts toward time and sales and volume
enum class Printable : char { no = 'N', yes = 'Y' };

[[nodiscard]] constexpr bool is_defined(Printable printable) noexcept {
    return printable == Printable::no || printable == Printable::yes;
}

enum class CrossType : char { opening = 'O', closing = 'C', halted_or_ipo = 'H' };

[[nodiscard]] constexpr bool is_defined(CrossType type) noexcept {
    return type == CrossType::opening || type == CrossType::closing ||
           type == CrossType::halted_or_ipo;
}

namespace layout::add_order {
inline constexpr Code<ItchType, 0> type;
inline constexpr BigEndian<std::uint16_t, 1> locate;
inline constexpr BigEndian<std::uint16_t, 3> tracking;
inline constexpr TimeField<6, 5> time;
inline constexpr BigEndian<std::uint64_t, 11> ref;
inline constexpr Code<Side, 19> side;
inline constexpr BigEndian<std::uint32_t, 20> shares;
inline constexpr Alpha<8, 24> stock;
inline constexpr PriceField<4, 32> price;
inline constexpr std::size_t bytes = 36;
static_assert(tiling_error(bytes, type, locate, tracking, time, ref, side, shares, stock,
                           price) == 0);
}  // namespace layout::add_order

namespace layout::add_order_mpid {
inline constexpr Code<ItchType, 0> type;
inline constexpr BigEndian<std::uint16_t, 1> locate;
inline constexpr BigEndian<std::uint16_t, 3> tracking;
inline constexpr TimeField<6, 5> time;
inline constexpr BigEndian<std::uint64_t, 11> ref;
inline constexpr Code<Side, 19> side;
inline constexpr BigEndian<std::uint32_t, 20> shares;
inline constexpr Alpha<8, 24> stock;
inline constexpr PriceField<4, 32> price;
inline constexpr Alpha<4, 36> attribution;
inline constexpr std::size_t bytes = 40;
static_assert(tiling_error(bytes, type, locate, tracking, time, ref, side, shares, stock, price,
                           attribution) == 0);
}  // namespace layout::add_order_mpid

namespace layout::order_executed {
inline constexpr Code<ItchType, 0> type;
inline constexpr BigEndian<std::uint16_t, 1> locate;
inline constexpr BigEndian<std::uint16_t, 3> tracking;
inline constexpr TimeField<6, 5> time;
inline constexpr BigEndian<std::uint64_t, 11> ref;
inline constexpr BigEndian<std::uint32_t, 19> executed_shares;
inline constexpr BigEndian<std::uint64_t, 23> match;
inline constexpr std::size_t bytes = 31;
static_assert(tiling_error(bytes, type, locate, tracking, time, ref, executed_shares, match) == 0);
}  // namespace layout::order_executed

namespace layout::order_executed_with_price {
inline constexpr Code<ItchType, 0> type;
inline constexpr BigEndian<std::uint16_t, 1> locate;
inline constexpr BigEndian<std::uint16_t, 3> tracking;
inline constexpr TimeField<6, 5> time;
inline constexpr BigEndian<std::uint64_t, 11> ref;
inline constexpr BigEndian<std::uint32_t, 19> executed_shares;
inline constexpr BigEndian<std::uint64_t, 23> match;
inline constexpr Code<Printable, 31> printable;
inline constexpr PriceField<4, 32> execution_price;
inline constexpr std::size_t bytes = 36;
static_assert(tiling_error(bytes, type, locate, tracking, time, ref, executed_shares, match,
                           printable, execution_price) == 0);
}  // namespace layout::order_executed_with_price

namespace layout::order_cancel {
inline constexpr Code<ItchType, 0> type;
inline constexpr BigEndian<std::uint16_t, 1> locate;
inline constexpr BigEndian<std::uint16_t, 3> tracking;
inline constexpr TimeField<6, 5> time;
inline constexpr BigEndian<std::uint64_t, 11> ref;
inline constexpr BigEndian<std::uint32_t, 19> cancelled_shares;
inline constexpr std::size_t bytes = 23;
static_assert(tiling_error(bytes, type, locate, tracking, time, ref, cancelled_shares) == 0);
}  // namespace layout::order_cancel

namespace layout::order_delete {
inline constexpr Code<ItchType, 0> type;
inline constexpr BigEndian<std::uint16_t, 1> locate;
inline constexpr BigEndian<std::uint16_t, 3> tracking;
inline constexpr TimeField<6, 5> time;
inline constexpr BigEndian<std::uint64_t, 11> ref;
inline constexpr std::size_t bytes = 19;
static_assert(tiling_error(bytes, type, locate, tracking, time, ref) == 0);
}  // namespace layout::order_delete

namespace layout::order_replace {
inline constexpr Code<ItchType, 0> type;
inline constexpr BigEndian<std::uint16_t, 1> locate;
inline constexpr BigEndian<std::uint16_t, 3> tracking;
inline constexpr TimeField<6, 5> time;
inline constexpr BigEndian<std::uint64_t, 11> old_ref;
inline constexpr BigEndian<std::uint64_t, 19> new_ref;
inline constexpr BigEndian<std::uint32_t, 27> shares;
inline constexpr PriceField<4, 31> price;
inline constexpr std::size_t bytes = 35;
static_assert(tiling_error(bytes, type, locate, tracking, time, old_ref, new_ref, shares,
                           price) == 0);
}  // namespace layout::order_replace

namespace layout::trade {
inline constexpr Code<ItchType, 0> type;
inline constexpr BigEndian<std::uint16_t, 1> locate;
inline constexpr BigEndian<std::uint16_t, 3> tracking;
inline constexpr TimeField<6, 5> time;
inline constexpr BigEndian<std::uint64_t, 11> ref;
inline constexpr Code<Side, 19> side;
inline constexpr BigEndian<std::uint32_t, 20> shares;
inline constexpr Alpha<8, 24> stock;
inline constexpr PriceField<4, 32> price;
inline constexpr BigEndian<std::uint64_t, 36> match;
inline constexpr std::size_t bytes = 44;
static_assert(tiling_error(bytes, type, locate, tracking, time, ref, side, shares, stock, price,
                           match) == 0);
}  // namespace layout::trade

namespace layout::cross_trade {
inline constexpr Code<ItchType, 0> type;
inline constexpr BigEndian<std::uint16_t, 1> locate;
inline constexpr BigEndian<std::uint16_t, 3> tracking;
inline constexpr TimeField<6, 5> time;
inline constexpr BigEndian<std::uint64_t, 11> shares;
inline constexpr Alpha<8, 19> stock;
inline constexpr PriceField<4, 27> cross_price;
inline constexpr BigEndian<std::uint64_t, 31> match;
inline constexpr Code<CrossType, 39> cross_type;
inline constexpr std::size_t bytes = 40;
static_assert(tiling_error(bytes, type, locate, tracking, time, shares, stock, cross_price, match,
                           cross_type) == 0);
}  // namespace layout::cross_trade

namespace layout::broken_trade {
inline constexpr Code<ItchType, 0> type;
inline constexpr BigEndian<std::uint16_t, 1> locate;
inline constexpr BigEndian<std::uint16_t, 3> tracking;
inline constexpr TimeField<6, 5> time;
inline constexpr BigEndian<std::uint64_t, 11> match;
inline constexpr std::size_t bytes = 19;
static_assert(tiling_error(bytes, type, locate, tracking, time, match) == 0);
}  // namespace layout::broken_trade

// Members run from the widest alignment down so no struct carries padding it could avoid

struct AddOrder {
    static constexpr ItchType type = ItchType::add_order;
    static constexpr std::size_t bytes = layout::add_order::bytes;
    DayNanos time{};
    std::uint64_t ref{};
    Price price{};
    std::uint32_t shares{};
    std::uint16_t locate{};
    std::uint16_t tracking{};
    Side side{};
    Symbol stock{};
    bool operator==(const AddOrder&) const = default;
};

struct AddOrderMpid {
    static constexpr ItchType type = ItchType::add_order_mpid;
    static constexpr std::size_t bytes = layout::add_order_mpid::bytes;
    DayNanos time{};
    std::uint64_t ref{};
    Price price{};
    std::uint32_t shares{};
    std::uint16_t locate{};
    std::uint16_t tracking{};
    Side side{};
    Symbol stock{};
    Mpid attribution{};
    bool operator==(const AddOrderMpid&) const = default;
};

struct OrderExecuted {
    static constexpr ItchType type = ItchType::order_executed;
    static constexpr std::size_t bytes = layout::order_executed::bytes;
    DayNanos time{};
    std::uint64_t ref{};
    std::uint64_t match{};
    std::uint32_t executed_shares{};
    std::uint16_t locate{};
    std::uint16_t tracking{};
    bool operator==(const OrderExecuted&) const = default;
};

struct OrderExecutedWithPrice {
    static constexpr ItchType type = ItchType::order_executed_with_price;
    static constexpr std::size_t bytes = layout::order_executed_with_price::bytes;
    DayNanos time{};
    std::uint64_t ref{};
    std::uint64_t match{};
    Price execution_price{};
    std::uint32_t executed_shares{};
    std::uint16_t locate{};
    std::uint16_t tracking{};
    Printable printable{};
    bool operator==(const OrderExecutedWithPrice&) const = default;
};

struct OrderCancel {
    static constexpr ItchType type = ItchType::order_cancel;
    static constexpr std::size_t bytes = layout::order_cancel::bytes;
    DayNanos time{};
    std::uint64_t ref{};
    std::uint32_t cancelled_shares{};
    std::uint16_t locate{};
    std::uint16_t tracking{};
    bool operator==(const OrderCancel&) const = default;
};

struct OrderDelete {
    static constexpr ItchType type = ItchType::order_delete;
    static constexpr std::size_t bytes = layout::order_delete::bytes;
    DayNanos time{};
    std::uint64_t ref{};
    std::uint16_t locate{};
    std::uint16_t tracking{};
    bool operator==(const OrderDelete&) const = default;
};

struct OrderReplace {
    static constexpr ItchType type = ItchType::order_replace;
    static constexpr std::size_t bytes = layout::order_replace::bytes;
    DayNanos time{};
    std::uint64_t old_ref{};
    std::uint64_t new_ref{};
    Price price{};
    std::uint32_t shares{};
    std::uint16_t locate{};
    std::uint16_t tracking{};
    bool operator==(const OrderReplace&) const = default;
};

struct Trade {
    static constexpr ItchType type = ItchType::trade;
    static constexpr std::size_t bytes = layout::trade::bytes;
    DayNanos time{};
    std::uint64_t ref{};
    Price price{};
    std::uint64_t match{};
    std::uint32_t shares{};
    std::uint16_t locate{};
    std::uint16_t tracking{};
    Side side{};
    Symbol stock{};
    bool operator==(const Trade&) const = default;
};

struct CrossTrade {
    static constexpr ItchType type = ItchType::cross_trade;
    static constexpr std::size_t bytes = layout::cross_trade::bytes;
    DayNanos time{};
    std::uint64_t shares{};
    Price cross_price{};
    std::uint64_t match{};
    std::uint16_t locate{};
    std::uint16_t tracking{};
    Symbol stock{};
    CrossType cross_type{};
    bool operator==(const CrossTrade&) const = default;
};

struct BrokenTrade {
    static constexpr ItchType type = ItchType::broken_trade;
    static constexpr std::size_t bytes = layout::broken_trade::bytes;
    DayNanos time{};
    std::uint64_t match{};
    std::uint16_t locate{};
    std::uint16_t tracking{};
    bool operator==(const BrokenTrade&) const = default;
};

// Each decoder returns nothing unless the message has exactly its type's length and type byte
[[nodiscard]] std::optional<AddOrder> decode_add_order(std::span<const std::byte> message) noexcept;
[[nodiscard]] std::optional<AddOrderMpid> decode_add_order_mpid(
    std::span<const std::byte> message) noexcept;
[[nodiscard]] std::optional<OrderExecuted> decode_order_executed(
    std::span<const std::byte> message) noexcept;
[[nodiscard]] std::optional<OrderExecutedWithPrice> decode_order_executed_with_price(
    std::span<const std::byte> message) noexcept;
[[nodiscard]] std::optional<OrderCancel> decode_order_cancel(
    std::span<const std::byte> message) noexcept;
[[nodiscard]] std::optional<OrderDelete> decode_order_delete(
    std::span<const std::byte> message) noexcept;
[[nodiscard]] std::optional<OrderReplace> decode_order_replace(
    std::span<const std::byte> message) noexcept;
[[nodiscard]] std::optional<Trade> decode_trade(std::span<const std::byte> message) noexcept;
[[nodiscard]] std::optional<CrossTrade> decode_cross_trade(
    std::span<const std::byte> message) noexcept;
[[nodiscard]] std::optional<BrokenTrade> decode_broken_trade(
    std::span<const std::byte> message) noexcept;

void encode(const AddOrder& value, std::span<std::byte, layout::add_order::bytes> out) noexcept;
void encode(const AddOrderMpid& value,
            std::span<std::byte, layout::add_order_mpid::bytes> out) noexcept;
void encode(const OrderExecuted& value,
            std::span<std::byte, layout::order_executed::bytes> out) noexcept;
void encode(const OrderExecutedWithPrice& value,
            std::span<std::byte, layout::order_executed_with_price::bytes> out) noexcept;
void encode(const OrderCancel& value,
            std::span<std::byte, layout::order_cancel::bytes> out) noexcept;
void encode(const OrderDelete& value,
            std::span<std::byte, layout::order_delete::bytes> out) noexcept;
void encode(const OrderReplace& value,
            std::span<std::byte, layout::order_replace::bytes> out) noexcept;
void encode(const Trade& value, std::span<std::byte, layout::trade::bytes> out) noexcept;
void encode(const CrossTrade& value, std::span<std::byte, layout::cross_trade::bytes> out) noexcept;
void encode(const BrokenTrade& value,
            std::span<std::byte, layout::broken_trade::bytes> out) noexcept;

}  // namespace darkstar::messages::itch
