#pragma once

#include "darkstar/messages/Dispatch.h"
#include "darkstar/messages/Fields.h"
#include "darkstar/messages/Types.h"

#include <array>
#include <bit>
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

// The day's phases, from the first message to the last
enum class EventCode : char {
    start_of_messages = 'O',
    start_of_system_hours = 'S',
    start_of_market_hours = 'Q',
    end_of_market_hours = 'M',
    end_of_system_hours = 'E',
    end_of_messages = 'C',
};

[[nodiscard]] constexpr bool is_defined(EventCode value) noexcept {
    switch (value) {
    case EventCode::start_of_messages:
    case EventCode::start_of_system_hours:
    case EventCode::start_of_market_hours:
    case EventCode::end_of_market_hours:
    case EventCode::end_of_system_hours:
    case EventCode::end_of_messages:
        return true;
    }
    return false;
}

// The listing market or Nasdaq tier
enum class MarketCategory : char {
    nasdaq_global_select = 'Q',
    nasdaq_global = 'G',
    nasdaq_capital = 'S',
    nyse = 'N',
    nyse_american = 'A',
    nyse_arca = 'P',
    bats_z = 'Z',
    investors_exchange = 'V',
    not_available = ' ',
};

[[nodiscard]] constexpr bool is_defined(MarketCategory value) noexcept {
    switch (value) {
    case MarketCategory::nasdaq_global_select:
    case MarketCategory::nasdaq_global:
    case MarketCategory::nasdaq_capital:
    case MarketCategory::nyse:
    case MarketCategory::nyse_american:
    case MarketCategory::nyse_arca:
    case MarketCategory::bats_z:
    case MarketCategory::investors_exchange:
    case MarketCategory::not_available:
        return true;
    }
    return false;
}

// Whether a Nasdaq listed issuer meets its continued listing requirements
enum class FinancialStatus : char {
    deficient = 'D',
    delinquent = 'E',
    bankrupt = 'Q',
    suspended = 'S',
    deficient_and_bankrupt = 'G',
    deficient_and_delinquent = 'H',
    delinquent_and_bankrupt = 'J',
    deficient_delinquent_and_bankrupt = 'K',
    creations_or_redemptions_suspended = 'C',
    normal = 'N',
    not_available = ' ',
};

[[nodiscard]] constexpr bool is_defined(FinancialStatus value) noexcept {
    switch (value) {
    case FinancialStatus::deficient:
    case FinancialStatus::delinquent:
    case FinancialStatus::bankrupt:
    case FinancialStatus::suspended:
    case FinancialStatus::deficient_and_bankrupt:
    case FinancialStatus::deficient_and_delinquent:
    case FinancialStatus::delinquent_and_bankrupt:
    case FinancialStatus::deficient_delinquent_and_bankrupt:
    case FinancialStatus::creations_or_redemptions_suspended:
    case FinancialStatus::normal:
    case FinancialStatus::not_available:
        return true;
    }
    return false;
}

enum class YesNo : char { yes = 'Y', no = 'N' };

[[nodiscard]] constexpr bool is_defined(YesNo value) noexcept {
    switch (value) {
    case YesNo::yes:
    case YesNo::no:
        return true;
    }
    return false;
}

// A yes or no that some issues leave blank
enum class YesNoOrBlank : char { yes = 'Y', no = 'N', not_available = ' ' };

[[nodiscard]] constexpr bool is_defined(YesNoOrBlank value) noexcept {
    switch (value) {
    case YesNoOrBlank::yes:
    case YesNoOrBlank::no:
    case YesNoOrBlank::not_available:
        return true;
    }
    return false;
}

enum class IssueClassification : char {
    american_depositary_share = 'A',
    bond = 'B',
    common_stock = 'C',
    depository_receipt = 'F',
    rule_144a = 'I',
    limited_partnership = 'L',
    notes = 'N',
    ordinary_share = 'O',
    preferred_stock = 'P',
    other_securities = 'Q',
    right = 'R',
    shares_of_beneficial_interest = 'S',
    convertible_debenture = 'T',
    unit = 'U',
    units_of_beneficial_interest = 'V',
    warrant = 'W',
};

[[nodiscard]] constexpr bool is_defined(IssueClassification value) noexcept {
    switch (value) {
    case IssueClassification::american_depositary_share:
    case IssueClassification::bond:
    case IssueClassification::common_stock:
    case IssueClassification::depository_receipt:
    case IssueClassification::rule_144a:
    case IssueClassification::limited_partnership:
    case IssueClassification::notes:
    case IssueClassification::ordinary_share:
    case IssueClassification::preferred_stock:
    case IssueClassification::other_securities:
    case IssueClassification::right:
    case IssueClassification::shares_of_beneficial_interest:
    case IssueClassification::convertible_debenture:
    case IssueClassification::unit:
    case IssueClassification::units_of_beneficial_interest:
    case IssueClassification::warrant:
        return true;
    }
    return false;
}

// Firms show only live issues on public displays
enum class Authenticity : char { live = 'P', test = 'T' };

[[nodiscard]] constexpr bool is_defined(Authenticity value) noexcept {
    switch (value) {
    case Authenticity::live:
    case Authenticity::test:
        return true;
    }
    return false;
}

// Which limit up limit down band calculation applies
enum class LuldTier : char { tier_1 = '1', tier_2 = '2', not_available = ' ' };

[[nodiscard]] constexpr bool is_defined(LuldTier value) noexcept {
    switch (value) {
    case LuldTier::tier_1:
    case LuldTier::tier_2:
    case LuldTier::not_available:
        return true;
    }
    return false;
}

enum class TradingState : char { halted = 'H', paused = 'P', quotation_only = 'Q', trading = 'T' };

[[nodiscard]] constexpr bool is_defined(TradingState value) noexcept {
    switch (value) {
    case TradingState::halted:
    case TradingState::paused:
    case TradingState::quotation_only:
    case TradingState::trading:
        return true;
    }
    return false;
}

// The short sale price test restriction under Reg SHO Rule 201
enum class RegShoAction : char {
    no_price_test = '0',
    restricted_intraday_drop = '1',
    restriction_remains = '2',
};

[[nodiscard]] constexpr bool is_defined(RegShoAction value) noexcept {
    switch (value) {
    case RegShoAction::no_price_test:
    case RegShoAction::restricted_intraday_drop:
    case RegShoAction::restriction_remains:
        return true;
    }
    return false;
}

// Registration under Regulation M Rules 101 and 104
enum class MarketMakerMode : char {
    normal = 'N',
    passive = 'P',
    syndicate = 'S',
    pre_syndicate = 'R',
    penalty = 'L',
};

[[nodiscard]] constexpr bool is_defined(MarketMakerMode value) noexcept {
    switch (value) {
    case MarketMakerMode::normal:
    case MarketMakerMode::passive:
    case MarketMakerMode::syndicate:
    case MarketMakerMode::pre_syndicate:
    case MarketMakerMode::penalty:
        return true;
    }
    return false;
}

enum class ParticipantState : char {
    active = 'A',
    excused = 'E',
    withdrawn = 'W',
    suspended = 'S',
    deleted = 'D',
};

[[nodiscard]] constexpr bool is_defined(ParticipantState value) noexcept {
    switch (value) {
    case ParticipantState::active:
    case ParticipantState::excused:
    case ParticipantState::withdrawn:
    case ParticipantState::suspended:
    case ParticipantState::deleted:
        return true;
    }
    return false;
}

enum class BreachedLevel : char { level_1 = '1', level_2 = '2', level_3 = '3' };

[[nodiscard]] constexpr bool is_defined(BreachedLevel value) noexcept {
    switch (value) {
    case BreachedLevel::level_1:
    case BreachedLevel::level_2:
    case BreachedLevel::level_3:
        return true;
    }
    return false;
}

enum class ReleaseQualifier : char { anticipated = 'A', canceled_or_postponed = 'C' };

[[nodiscard]] constexpr bool is_defined(ReleaseQualifier value) noexcept {
    switch (value) {
    case ReleaseQualifier::anticipated:
    case ReleaseQualifier::canceled_or_postponed:
        return true;
    }
    return false;
}

// The Nasdaq market an operational halt applies to
enum class MarketCode : char { nasdaq = 'Q', bx = 'B', psx = 'X' };

[[nodiscard]] constexpr bool is_defined(MarketCode value) noexcept {
    switch (value) {
    case MarketCode::nasdaq:
    case MarketCode::bx:
    case MarketCode::psx:
        return true;
    }
    return false;
}

enum class HaltAction : char { halted = 'H', resumed = 'T' };

[[nodiscard]] constexpr bool is_defined(HaltAction value) noexcept {
    switch (value) {
    case HaltAction::halted:
    case HaltAction::resumed:
        return true;
    }
    return false;
}

enum class ImbalanceDirection : char {
    buy = 'B',
    sell = 'S',
    none = 'N',
    insufficient_orders = 'O',
    paused = 'P',
};

[[nodiscard]] constexpr bool is_defined(ImbalanceDirection value) noexcept {
    switch (value) {
    case ImbalanceDirection::buy:
    case ImbalanceDirection::sell:
    case ImbalanceDirection::none:
    case ImbalanceDirection::insufficient_orders:
    case ImbalanceDirection::paused:
        return true;
    }
    return false;
}

// Cross Trade's cross types and the extended trading close
enum class ImbalanceCrossType : char {
    opening = 'O',
    closing = 'C',
    halted_or_ipo = 'H',
    extended_trading_close = 'A',
};

[[nodiscard]] constexpr bool is_defined(ImbalanceCrossType value) noexcept {
    switch (value) {
    case ImbalanceCrossType::opening:
    case ImbalanceCrossType::closing:
    case ImbalanceCrossType::halted_or_ipo:
    case ImbalanceCrossType::extended_trading_close:
        return true;
    }
    return false;
}

// How far the near price is from the current reference price
enum class PriceVariation : char {
    less_than_1_percent = 'L',
    from_1_percent = '1',
    from_2_percent = '2',
    from_3_percent = '3',
    from_4_percent = '4',
    from_5_percent = '5',
    from_6_percent = '6',
    from_7_percent = '7',
    from_8_percent = '8',
    from_9_percent = '9',
    from_10_percent = 'A',
    from_20_percent = 'B',
    from_30_percent = 'C',
    not_available = ' ',
};

[[nodiscard]] constexpr bool is_defined(PriceVariation value) noexcept {
    switch (value) {
    case PriceVariation::less_than_1_percent:
    case PriceVariation::from_1_percent:
    case PriceVariation::from_2_percent:
    case PriceVariation::from_3_percent:
    case PriceVariation::from_4_percent:
    case PriceVariation::from_5_percent:
    case PriceVariation::from_6_percent:
    case PriceVariation::from_7_percent:
    case PriceVariation::from_8_percent:
    case PriceVariation::from_9_percent:
    case PriceVariation::from_10_percent:
    case PriceVariation::from_20_percent:
    case PriceVariation::from_30_percent:
    case PriceVariation::not_available:
        return true;
    }
    return false;
}

// Where retail price improvement orders are resting
enum class InterestFlag : char { buy = 'B', sell = 'S', both = 'A', none = 'N' };

[[nodiscard]] constexpr bool is_defined(InterestFlag value) noexcept {
    switch (value) {
    case InterestFlag::buy:
    case InterestFlag::sell:
    case InterestFlag::both:
    case InterestFlag::none:
        return true;
    }
    return false;
}

namespace detail {
// A code's characters without the literal's closing NUL
template <std::size_t N>
consteval std::array<char, N - 1> text_code(const char (&text)[N]) noexcept {
    std::array<char, N - 1> code{};
    for (std::size_t i = 0; i + 1 < N; ++i) {
        code[i] = text[i];
    }
    return code;
}
}  // namespace detail

// The specification's trading action reasons, left justified, and four spaces when none is given.
// Codes compare as integers so the compiler turns the table into branches instead of a scan
[[nodiscard]] constexpr bool is_trading_action_reason(std::array<char, 4> reason) noexcept {
    using detail::text_code;
    constexpr std::array reasons{
        text_code("T1  "), text_code("T2  "), text_code("T5  "), text_code("T6  "),
        text_code("T8  "), text_code("T12 "), text_code("H4  "), text_code("H9  "),
        text_code("H10 "), text_code("H11 "), text_code("O1  "), text_code("LUDP"),
        text_code("LUDS"), text_code("MWC1"), text_code("MWC2"), text_code("MWC3"),
        text_code("MWC0"), text_code("IPO1"), text_code("M1  "), text_code("M2  "),
        text_code("T3  "), text_code("T7  "), text_code("R4  "), text_code("R9  "),
        text_code("C3  "), text_code("C4  "), text_code("C9  "), text_code("C11 "),
        text_code("MWCQ"), text_code("R1  "), text_code("R2  "), text_code("IPOQ"),
        text_code("IPOE"), text_code("    ")};
    const auto wanted = std::bit_cast<std::uint32_t>(reason);
    for (const auto& known : reasons) {
        if (std::bit_cast<std::uint32_t>(known) == wanted) {
            return true;
        }
    }
    return false;
}

// The specification's issue sub types, left justified
[[nodiscard]] constexpr bool is_issue_sub_type(std::array<char, 2> sub_type) noexcept {
    using detail::text_code;
    constexpr std::array sub_types{
        text_code("A "), text_code("AI"), text_code("B "), text_code("C "), text_code("CB"),
        text_code("CF"), text_code("CL"), text_code("CM"), text_code("CO"), text_code("CT"),
        text_code("CU"), text_code("CW"), text_code("D "), text_code("E "), text_code("EG"),
        text_code("EI"), text_code("EM"), text_code("EN"), text_code("EU"), text_code("F "),
        text_code("FI"), text_code("FL"), text_code("G "), text_code("I "), text_code("IR"),
        text_code("IW"), text_code("IX"), text_code("J "), text_code("L "), text_code("LL"),
        text_code("M "), text_code("MF"), text_code("ML"), text_code("MT"), text_code("N "),
        text_code("O "), text_code("P "), text_code("PP"), text_code("PU"), text_code("Q "),
        text_code("R "), text_code("RC"), text_code("RF"), text_code("RT"), text_code("RU"),
        text_code("S "), text_code("SC"), text_code("SI"), text_code("T "), text_code("TC"),
        text_code("TU"), text_code("U "), text_code("V "), text_code("W "), text_code("WC"),
        text_code("X "), text_code("Y "), text_code("Z ")};
    const auto wanted = std::bit_cast<std::uint16_t>(sub_type);
    for (const auto& known : sub_types) {
        if (std::bit_cast<std::uint16_t>(known) == wanted) {
            return true;
        }
    }
    return false;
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

namespace layout::system_event {
inline constexpr Code<ItchType, 0> type;
inline constexpr BigEndian<std::uint16_t, 1> locate;
inline constexpr BigEndian<std::uint16_t, 3> tracking;
inline constexpr TimeField<6, 5> time;
inline constexpr Code<EventCode, 11> event_code;
inline constexpr std::size_t bytes = 12;
static_assert(tiling_error(bytes, type, locate, tracking, time, event_code) == 0);
}  // namespace layout::system_event

namespace layout::stock_directory {
inline constexpr Code<ItchType, 0> type;
inline constexpr BigEndian<std::uint16_t, 1> locate;
inline constexpr BigEndian<std::uint16_t, 3> tracking;
inline constexpr TimeField<6, 5> time;
inline constexpr Alpha<8, 11> stock;
inline constexpr Code<MarketCategory, 19> market_category;
inline constexpr Code<FinancialStatus, 20> financial_status_indicator;
inline constexpr BigEndian<std::uint32_t, 21> round_lot_size;
inline constexpr Code<YesNo, 25> round_lots_only;
inline constexpr Code<IssueClassification, 26> issue_classification;
inline constexpr Alpha<2, 27> issue_sub_type;
inline constexpr Code<Authenticity, 29> authenticity;
inline constexpr Code<YesNoOrBlank, 30> short_sale_threshold_indicator;
inline constexpr Code<YesNoOrBlank, 31> ipo_flag;
inline constexpr Code<LuldTier, 32> luld_reference_price_tier;
inline constexpr Code<YesNoOrBlank, 33> etp_flag;
inline constexpr BigEndian<std::uint32_t, 34> etp_leverage_factor;
inline constexpr Code<YesNo, 38> inverse_indicator;
inline constexpr std::size_t bytes = 39;
static_assert(tiling_error(bytes, type, locate, tracking, time, stock, market_category,
                           financial_status_indicator, round_lot_size, round_lots_only,
                           issue_classification, issue_sub_type, authenticity,
                           short_sale_threshold_indicator, ipo_flag, luld_reference_price_tier,
                           etp_flag, etp_leverage_factor, inverse_indicator) == 0);
}  // namespace layout::stock_directory

namespace layout::stock_trading_action {
inline constexpr Code<ItchType, 0> type;
inline constexpr BigEndian<std::uint16_t, 1> locate;
inline constexpr BigEndian<std::uint16_t, 3> tracking;
inline constexpr TimeField<6, 5> time;
inline constexpr Alpha<8, 11> stock;
inline constexpr Code<TradingState, 19> trading_state;
inline constexpr Alpha<1, 20> reserved;
inline constexpr Alpha<4, 21> reason;
inline constexpr std::size_t bytes = 25;
static_assert(tiling_error(bytes, type, locate, tracking, time, stock, trading_state, reserved,
                           reason) == 0);
}  // namespace layout::stock_trading_action

namespace layout::reg_sho_restriction {
inline constexpr Code<ItchType, 0> type;
inline constexpr BigEndian<std::uint16_t, 1> locate;
inline constexpr BigEndian<std::uint16_t, 3> tracking;
inline constexpr TimeField<6, 5> time;
inline constexpr Alpha<8, 11> stock;
inline constexpr Code<RegShoAction, 19> reg_sho_action;
inline constexpr std::size_t bytes = 20;
static_assert(tiling_error(bytes, type, locate, tracking, time, stock, reg_sho_action) == 0);
}  // namespace layout::reg_sho_restriction

namespace layout::market_participant_position {
inline constexpr Code<ItchType, 0> type;
inline constexpr BigEndian<std::uint16_t, 1> locate;
inline constexpr BigEndian<std::uint16_t, 3> tracking;
inline constexpr TimeField<6, 5> time;
inline constexpr Alpha<4, 11> mpid;
inline constexpr Alpha<8, 15> stock;
inline constexpr Code<YesNo, 23> primary_market_maker;
inline constexpr Code<MarketMakerMode, 24> market_maker_mode;
inline constexpr Code<ParticipantState, 25> market_participant_state;
inline constexpr std::size_t bytes = 26;
static_assert(tiling_error(bytes, type, locate, tracking, time, mpid, stock, primary_market_maker,
                           market_maker_mode, market_participant_state) == 0);
}  // namespace layout::market_participant_position

namespace layout::mwcb_decline_level {
inline constexpr Code<ItchType, 0> type;
inline constexpr BigEndian<std::uint16_t, 1> locate;
inline constexpr BigEndian<std::uint16_t, 3> tracking;
inline constexpr TimeField<6, 5> time;
inline constexpr Price8Field<11> level_1;
inline constexpr Price8Field<19> level_2;
inline constexpr Price8Field<27> level_3;
inline constexpr std::size_t bytes = 35;
static_assert(tiling_error(bytes, type, locate, tracking, time, level_1, level_2, level_3) == 0);
}  // namespace layout::mwcb_decline_level

namespace layout::mwcb_status {
inline constexpr Code<ItchType, 0> type;
inline constexpr BigEndian<std::uint16_t, 1> locate;
inline constexpr BigEndian<std::uint16_t, 3> tracking;
inline constexpr TimeField<6, 5> time;
inline constexpr Code<BreachedLevel, 11> breached_level;
inline constexpr std::size_t bytes = 12;
static_assert(tiling_error(bytes, type, locate, tracking, time, breached_level) == 0);
}  // namespace layout::mwcb_status

namespace layout::ipo_quoting_period_update {
inline constexpr Code<ItchType, 0> type;
inline constexpr BigEndian<std::uint16_t, 1> locate;
inline constexpr BigEndian<std::uint16_t, 3> tracking;
inline constexpr TimeField<6, 5> time;
inline constexpr Alpha<8, 11> stock;
inline constexpr BigEndian<std::uint32_t, 19> ipo_quotation_release_time;
inline constexpr Code<ReleaseQualifier, 23> ipo_quotation_release_qualifier;
inline constexpr PriceField<4, 24> ipo_price;
inline constexpr std::size_t bytes = 28;
static_assert(tiling_error(bytes, type, locate, tracking, time, stock, ipo_quotation_release_time,
                           ipo_quotation_release_qualifier, ipo_price) == 0);
}  // namespace layout::ipo_quoting_period_update

namespace layout::luld_auction_collar {
inline constexpr Code<ItchType, 0> type;
inline constexpr BigEndian<std::uint16_t, 1> locate;
inline constexpr BigEndian<std::uint16_t, 3> tracking;
inline constexpr TimeField<6, 5> time;
inline constexpr Alpha<8, 11> stock;
inline constexpr PriceField<4, 19> auction_collar_reference_price;
inline constexpr PriceField<4, 23> upper_auction_collar_price;
inline constexpr PriceField<4, 27> lower_auction_collar_price;
inline constexpr BigEndian<std::uint32_t, 31> auction_collar_extension;
inline constexpr std::size_t bytes = 35;
static_assert(tiling_error(bytes, type, locate, tracking, time, stock,
                           auction_collar_reference_price, upper_auction_collar_price,
                           lower_auction_collar_price, auction_collar_extension) == 0);
}  // namespace layout::luld_auction_collar

namespace layout::operational_halt {
inline constexpr Code<ItchType, 0> type;
inline constexpr BigEndian<std::uint16_t, 1> locate;
inline constexpr BigEndian<std::uint16_t, 3> tracking;
inline constexpr TimeField<6, 5> time;
inline constexpr Alpha<8, 11> stock;
inline constexpr Code<MarketCode, 19> market_code;
inline constexpr Code<HaltAction, 20> operational_halt_action;
inline constexpr std::size_t bytes = 21;
static_assert(tiling_error(bytes, type, locate, tracking, time, stock, market_code,
                           operational_halt_action) == 0);
}  // namespace layout::operational_halt

namespace layout::net_order_imbalance {
inline constexpr Code<ItchType, 0> type;
inline constexpr BigEndian<std::uint16_t, 1> locate;
inline constexpr BigEndian<std::uint16_t, 3> tracking;
inline constexpr TimeField<6, 5> time;
inline constexpr BigEndian<std::uint64_t, 11> paired_shares;
inline constexpr BigEndian<std::uint64_t, 19> imbalance_shares;
inline constexpr Code<ImbalanceDirection, 27> imbalance_direction;
inline constexpr Alpha<8, 28> stock;
inline constexpr PriceField<4, 36> far_price;
inline constexpr PriceField<4, 40> near_price;
inline constexpr PriceField<4, 44> current_reference_price;
inline constexpr Code<ImbalanceCrossType, 48> cross_type;
inline constexpr Code<PriceVariation, 49> price_variation_indicator;
inline constexpr std::size_t bytes = 50;
static_assert(tiling_error(bytes, type, locate, tracking, time, paired_shares, imbalance_shares,
                           imbalance_direction, stock, far_price, near_price,
                           current_reference_price, cross_type, price_variation_indicator) == 0);
}  // namespace layout::net_order_imbalance

namespace layout::retail_price_improvement {
inline constexpr Code<ItchType, 0> type;
inline constexpr BigEndian<std::uint16_t, 1> locate;
inline constexpr BigEndian<std::uint16_t, 3> tracking;
inline constexpr TimeField<6, 5> time;
inline constexpr Alpha<8, 11> stock;
inline constexpr Code<InterestFlag, 19> interest_flag;
inline constexpr std::size_t bytes = 20;
static_assert(tiling_error(bytes, type, locate, tracking, time, stock, interest_flag) == 0);
}  // namespace layout::retail_price_improvement

namespace layout::direct_listing_price_discovery {
inline constexpr Code<ItchType, 0> type;
inline constexpr BigEndian<std::uint16_t, 1> locate;
inline constexpr BigEndian<std::uint16_t, 3> tracking;
inline constexpr TimeField<6, 5> time;
inline constexpr Alpha<8, 11> stock;
inline constexpr Code<YesNo, 19> open_eligibility_status;
inline constexpr PriceField<4, 20> minimum_allowable_price;
inline constexpr PriceField<4, 24> maximum_allowable_price;
inline constexpr PriceField<4, 28> near_execution_price;
inline constexpr BigEndian<std::uint64_t, 32> near_execution_time;
inline constexpr PriceField<4, 40> lower_price_range_collar;
inline constexpr PriceField<4, 44> upper_price_range_collar;
inline constexpr std::size_t bytes = 48;
static_assert(tiling_error(bytes, type, locate, tracking, time, stock, open_eligibility_status,
                           minimum_allowable_price, maximum_allowable_price, near_execution_price,
                           near_execution_time, lower_price_range_collar,
                           upper_price_range_collar) == 0);
}  // namespace layout::direct_listing_price_discovery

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

struct SystemEvent {
    static constexpr ItchType type = ItchType::system_event;
    static constexpr std::size_t bytes = layout::system_event::bytes;
    DayNanos time{};
    std::uint16_t locate{};
    std::uint16_t tracking{};
    EventCode event_code{};
    bool operator==(const SystemEvent&) const = default;
};

struct StockDirectory {
    static constexpr ItchType type = ItchType::stock_directory;
    static constexpr std::size_t bytes = layout::stock_directory::bytes;
    DayNanos time{};
    std::uint32_t round_lot_size{};
    std::uint32_t etp_leverage_factor{};
    std::uint16_t locate{};
    std::uint16_t tracking{};
    Symbol stock{};
    MarketCategory market_category{};
    FinancialStatus financial_status_indicator{};
    YesNo round_lots_only{};
    IssueClassification issue_classification{};
    std::array<char, 2> issue_sub_type{};
    Authenticity authenticity{};
    YesNoOrBlank short_sale_threshold_indicator{};
    YesNoOrBlank ipo_flag{};
    LuldTier luld_reference_price_tier{};
    YesNoOrBlank etp_flag{};
    YesNo inverse_indicator{};
    bool operator==(const StockDirectory&) const = default;
};

struct StockTradingAction {
    static constexpr ItchType type = ItchType::stock_trading_action;
    static constexpr std::size_t bytes = layout::stock_trading_action::bytes;
    DayNanos time{};
    std::uint16_t locate{};
    std::uint16_t tracking{};
    Symbol stock{};
    TradingState trading_state{};
    std::array<char, 1> reserved{};
    std::array<char, 4> reason{};
    bool operator==(const StockTradingAction&) const = default;
};

struct RegShoRestriction {
    static constexpr ItchType type = ItchType::reg_sho_restriction;
    static constexpr std::size_t bytes = layout::reg_sho_restriction::bytes;
    DayNanos time{};
    std::uint16_t locate{};
    std::uint16_t tracking{};
    Symbol stock{};
    RegShoAction reg_sho_action{};
    bool operator==(const RegShoRestriction&) const = default;
};

struct MarketParticipantPosition {
    static constexpr ItchType type = ItchType::market_participant_position;
    static constexpr std::size_t bytes = layout::market_participant_position::bytes;
    DayNanos time{};
    std::uint16_t locate{};
    std::uint16_t tracking{};
    Mpid mpid{};
    Symbol stock{};
    YesNo primary_market_maker{};
    MarketMakerMode market_maker_mode{};
    ParticipantState market_participant_state{};
    bool operator==(const MarketParticipantPosition&) const = default;
};

struct MwcbDeclineLevel {
    static constexpr ItchType type = ItchType::mwcb_decline_level;
    static constexpr std::size_t bytes = layout::mwcb_decline_level::bytes;
    DayNanos time{};
    Price8 level_1{};
    Price8 level_2{};
    Price8 level_3{};
    std::uint16_t locate{};
    std::uint16_t tracking{};
    bool operator==(const MwcbDeclineLevel&) const = default;
};

struct MwcbStatus {
    static constexpr ItchType type = ItchType::mwcb_status;
    static constexpr std::size_t bytes = layout::mwcb_status::bytes;
    DayNanos time{};
    std::uint16_t locate{};
    std::uint16_t tracking{};
    BreachedLevel breached_level{};
    bool operator==(const MwcbStatus&) const = default;
};

struct IpoQuotingPeriodUpdate {
    static constexpr ItchType type = ItchType::ipo_quoting_period_update;
    static constexpr std::size_t bytes = layout::ipo_quoting_period_update::bytes;
    DayNanos time{};
    Price ipo_price{};
    std::uint32_t ipo_quotation_release_time{};
    std::uint16_t locate{};
    std::uint16_t tracking{};
    Symbol stock{};
    ReleaseQualifier ipo_quotation_release_qualifier{};
    bool operator==(const IpoQuotingPeriodUpdate&) const = default;
};

struct LuldAuctionCollar {
    static constexpr ItchType type = ItchType::luld_auction_collar;
    static constexpr std::size_t bytes = layout::luld_auction_collar::bytes;
    DayNanos time{};
    Price auction_collar_reference_price{};
    Price upper_auction_collar_price{};
    Price lower_auction_collar_price{};
    std::uint32_t auction_collar_extension{};
    std::uint16_t locate{};
    std::uint16_t tracking{};
    Symbol stock{};
    bool operator==(const LuldAuctionCollar&) const = default;
};

struct OperationalHalt {
    static constexpr ItchType type = ItchType::operational_halt;
    static constexpr std::size_t bytes = layout::operational_halt::bytes;
    DayNanos time{};
    std::uint16_t locate{};
    std::uint16_t tracking{};
    Symbol stock{};
    MarketCode market_code{};
    HaltAction operational_halt_action{};
    bool operator==(const OperationalHalt&) const = default;
};

struct NetOrderImbalance {
    static constexpr ItchType type = ItchType::net_order_imbalance;
    static constexpr std::size_t bytes = layout::net_order_imbalance::bytes;
    DayNanos time{};
    std::uint64_t paired_shares{};
    std::uint64_t imbalance_shares{};
    Price far_price{};
    Price near_price{};
    Price current_reference_price{};
    std::uint16_t locate{};
    std::uint16_t tracking{};
    ImbalanceDirection imbalance_direction{};
    Symbol stock{};
    ImbalanceCrossType cross_type{};
    PriceVariation price_variation_indicator{};
    bool operator==(const NetOrderImbalance&) const = default;
};

struct RetailPriceImprovement {
    static constexpr ItchType type = ItchType::retail_price_improvement;
    static constexpr std::size_t bytes = layout::retail_price_improvement::bytes;
    DayNanos time{};
    std::uint16_t locate{};
    std::uint16_t tracking{};
    Symbol stock{};
    InterestFlag interest_flag{};
    bool operator==(const RetailPriceImprovement&) const = default;
};

struct DirectListingPriceDiscovery {
    static constexpr ItchType type = ItchType::direct_listing_price_discovery;
    static constexpr std::size_t bytes = layout::direct_listing_price_discovery::bytes;
    DayNanos time{};
    Price minimum_allowable_price{};
    Price maximum_allowable_price{};
    Price near_execution_price{};
    std::uint64_t near_execution_time{};
    Price lower_price_range_collar{};
    Price upper_price_range_collar{};
    std::uint16_t locate{};
    std::uint16_t tracking{};
    Symbol stock{};
    YesNo open_eligibility_status{};
    bool operator==(const DirectListingPriceDiscovery&) const = default;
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
[[nodiscard]] std::optional<SystemEvent> decode_system_event(
    std::span<const std::byte> message) noexcept;
[[nodiscard]] std::optional<StockDirectory> decode_stock_directory(
    std::span<const std::byte> message) noexcept;
[[nodiscard]] std::optional<StockTradingAction> decode_stock_trading_action(
    std::span<const std::byte> message) noexcept;
[[nodiscard]] std::optional<RegShoRestriction> decode_reg_sho_restriction(
    std::span<const std::byte> message) noexcept;
[[nodiscard]] std::optional<MarketParticipantPosition> decode_market_participant_position(
    std::span<const std::byte> message) noexcept;
[[nodiscard]] std::optional<MwcbDeclineLevel> decode_mwcb_decline_level(
    std::span<const std::byte> message) noexcept;
[[nodiscard]] std::optional<MwcbStatus> decode_mwcb_status(
    std::span<const std::byte> message) noexcept;
[[nodiscard]] std::optional<IpoQuotingPeriodUpdate> decode_ipo_quoting_period_update(
    std::span<const std::byte> message) noexcept;
[[nodiscard]] std::optional<LuldAuctionCollar> decode_luld_auction_collar(
    std::span<const std::byte> message) noexcept;
[[nodiscard]] std::optional<OperationalHalt> decode_operational_halt(
    std::span<const std::byte> message) noexcept;
[[nodiscard]] std::optional<NetOrderImbalance> decode_net_order_imbalance(
    std::span<const std::byte> message) noexcept;
[[nodiscard]] std::optional<RetailPriceImprovement> decode_retail_price_improvement(
    std::span<const std::byte> message) noexcept;
[[nodiscard]] std::optional<DirectListingPriceDiscovery> decode_direct_listing_price_discovery(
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
void encode(const SystemEvent& value,
            std::span<std::byte, layout::system_event::bytes> out) noexcept;
void encode(const StockDirectory& value,
            std::span<std::byte, layout::stock_directory::bytes> out) noexcept;
void encode(const StockTradingAction& value,
            std::span<std::byte, layout::stock_trading_action::bytes> out) noexcept;
void encode(const RegShoRestriction& value,
            std::span<std::byte, layout::reg_sho_restriction::bytes> out) noexcept;
void encode(const MarketParticipantPosition& value,
            std::span<std::byte, layout::market_participant_position::bytes> out) noexcept;
void encode(const MwcbDeclineLevel& value,
            std::span<std::byte, layout::mwcb_decline_level::bytes> out) noexcept;
void encode(const MwcbStatus& value, std::span<std::byte, layout::mwcb_status::bytes> out) noexcept;
void encode(const IpoQuotingPeriodUpdate& value,
            std::span<std::byte, layout::ipo_quoting_period_update::bytes> out) noexcept;
void encode(const LuldAuctionCollar& value,
            std::span<std::byte, layout::luld_auction_collar::bytes> out) noexcept;
void encode(const OperationalHalt& value,
            std::span<std::byte, layout::operational_halt::bytes> out) noexcept;
void encode(const NetOrderImbalance& value,
            std::span<std::byte, layout::net_order_imbalance::bytes> out) noexcept;
void encode(const RetailPriceImprovement& value,
            std::span<std::byte, layout::retail_price_improvement::bytes> out) noexcept;
void encode(const DirectListingPriceDiscovery& value,
            std::span<std::byte, layout::direct_listing_price_discovery::bytes> out) noexcept;

// Reads the type and stock locate without decoding, valid only while the message's bytes are
class ItchView {
public:
    explicit ItchView(std::span<const std::byte> message) noexcept : message_(message) {}

    [[nodiscard]] std::optional<ItchType> type() const noexcept {
        if (message_.empty()) {
            return std::nullopt;
        }
        return read(message_, Code<ItchType, 0>{});
    }

    // Every type has the stock locate at byte 1
    [[nodiscard]] std::optional<std::uint16_t> locate() const noexcept {
        if (message_.size() < 3) {
            return std::nullopt;
        }
        return read(message_, BigEndian<std::uint16_t, 1>{});
    }

private:
    std::span<const std::byte> message_;
};

// Decodes the message and passes it to handler.on, but only for the types the handler has an on for
template <class Handler>
[[nodiscard]] Dispatch dispatch_itch(std::span<const std::byte> message, Handler& handler) {
    if (message.empty()) {
        return Dispatch::bad_size;
    }
    switch (read(message, Code<ItchType, 0>{})) {
    case ItchType::system_event:
        return messages::detail::deliver<decode_system_event>(message, handler);
    case ItchType::stock_directory:
        return messages::detail::deliver<decode_stock_directory>(message, handler);
    case ItchType::stock_trading_action:
        return messages::detail::deliver<decode_stock_trading_action>(message, handler);
    case ItchType::reg_sho_restriction:
        return messages::detail::deliver<decode_reg_sho_restriction>(message, handler);
    case ItchType::market_participant_position:
        return messages::detail::deliver<decode_market_participant_position>(message, handler);
    case ItchType::mwcb_decline_level:
        return messages::detail::deliver<decode_mwcb_decline_level>(message, handler);
    case ItchType::mwcb_status:
        return messages::detail::deliver<decode_mwcb_status>(message, handler);
    case ItchType::ipo_quoting_period_update:
        return messages::detail::deliver<decode_ipo_quoting_period_update>(message, handler);
    case ItchType::luld_auction_collar:
        return messages::detail::deliver<decode_luld_auction_collar>(message, handler);
    case ItchType::operational_halt:
        return messages::detail::deliver<decode_operational_halt>(message, handler);
    case ItchType::add_order:
        return messages::detail::deliver<decode_add_order>(message, handler);
    case ItchType::add_order_mpid:
        return messages::detail::deliver<decode_add_order_mpid>(message, handler);
    case ItchType::order_executed:
        return messages::detail::deliver<decode_order_executed>(message, handler);
    case ItchType::order_executed_with_price:
        return messages::detail::deliver<decode_order_executed_with_price>(message, handler);
    case ItchType::order_cancel:
        return messages::detail::deliver<decode_order_cancel>(message, handler);
    case ItchType::order_delete:
        return messages::detail::deliver<decode_order_delete>(message, handler);
    case ItchType::order_replace:
        return messages::detail::deliver<decode_order_replace>(message, handler);
    case ItchType::trade:
        return messages::detail::deliver<decode_trade>(message, handler);
    case ItchType::cross_trade:
        return messages::detail::deliver<decode_cross_trade>(message, handler);
    case ItchType::broken_trade:
        return messages::detail::deliver<decode_broken_trade>(message, handler);
    case ItchType::net_order_imbalance:
        return messages::detail::deliver<decode_net_order_imbalance>(message, handler);
    case ItchType::retail_price_improvement:
        return messages::detail::deliver<decode_retail_price_improvement>(message, handler);
    case ItchType::direct_listing_price_discovery:
        return messages::detail::deliver<decode_direct_listing_price_discovery>(message, handler);
    }
    return Dispatch::unknown_type;
}

}  // namespace darkstar::messages::itch
