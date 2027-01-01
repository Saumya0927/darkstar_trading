#include "darkstar/messages/Codec_test.h"
#include "darkstar/messages/Itch.h"
#include "darkstar/messages/Text.h"

#include "darkstar/testkit/Property.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace darkstar::messages::itch {
namespace {

using namespace codec_test;

static_assert(plain<SystemEvent, StockDirectory, StockTradingAction, RegShoRestriction,
                    MarketParticipantPosition, MwcbDeclineLevel, MwcbStatus,
                    IpoQuotingPeriodUpdate, LuldAuctionCollar, OperationalHalt, NetOrderImbalance,
                    RetailPriceImprovement, DirectListingPriceDiscovery>);

constexpr std::array<unsigned char, 12> first_system_event{
    0x53, 0x00, 0x00, 0x00, 0x00, 0x09, 0xF6, 0x49, 0xC8, 0x0C, 0xD3, 0x4F};

// The start of messages, the day's first message, at 3:02:33
constexpr SystemEvent system_event{
    .time = DayNanos{10'953'404'452'051},
    .locate = 0,
    .tracking = 0,
    .event_code = EventCode::start_of_messages,
};

TEST(ItchReference, SystemEventRealBytes) {
    EXPECT_EQ(decode_system_event(from(first_system_event)), system_event);
    EXPECT_EQ(encoded(system_event), from(first_system_event));
}

testkit::Gen<SystemEvent> any_system_event() {
    return {[](testkit::Source& s) {
        return SystemEvent{.time = time48(s),
                           .locate = u16(s),
                           .tracking = u16(s),
                           .event_code = code<EventCode>(s)};
    }};
}

DARKSTAR_PROPERTY(ItchReference, SystemEventRoundTrips, any_system_event(),
                  [](const SystemEvent& v) {
    return round_trips(v, decode_system_event);
})

TEST(ItchReference, SystemEventRejectsWrongSize) {
    expect_rejects(from(first_system_event), decode_system_event);
}

TEST(ItchReference, SystemEventRenders) {
    EXPECT_EQ(rendered(system_event),
              "SystemEvent locate=0 tracking=0 time=10953404452051 event_code=O");
}

constexpr std::array<unsigned char, 39> first_stock_directory{
    0x52, 0x00, 0x01, 0x00, 0x00, 0x0A, 0x37, 0xD4, 0xC8, 0x05, 0x0B, 0x41,
    0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x4E, 0x20, 0x00, 0x00, 0x00,
    0x64, 0x4E, 0x43, 0x5A, 0x20, 0x50, 0x4E, 0x20, 0x31, 0x4E, 0x00, 0x00,
    0x00, 0x00, 0x4E};

// Agilent, the directory's first stock, a NYSE listed common stock in round lots of 100
constexpr StockDirectory stock_directory{
    .time = DayNanos{11'234'909'357'323},
    .round_lot_size = 100,
    .etp_leverage_factor = 0,
    .locate = 1,
    .tracking = 0,
    .stock = {'A', ' ', ' ', ' ', ' ', ' ', ' ', ' '},
    .market_category = MarketCategory::nyse,
    .financial_status_indicator = FinancialStatus::not_available,
    .round_lots_only = YesNo::no,
    .issue_classification = IssueClassification::common_stock,
    .issue_sub_type = {'Z', ' '},
    .authenticity = Authenticity::live,
    .short_sale_threshold_indicator = YesNoOrBlank::no,
    .ipo_flag = YesNoOrBlank::not_available,
    .luld_reference_price_tier = LuldTier::tier_1,
    .etp_flag = YesNoOrBlank::no,
    .inverse_indicator = YesNo::no,
};

TEST(ItchReference, StockDirectoryRealBytes) {
    EXPECT_EQ(decode_stock_directory(from(first_stock_directory)), stock_directory);
    EXPECT_EQ(encoded(stock_directory), from(first_stock_directory));
}

testkit::Gen<StockDirectory> any_stock_directory() {
    return {[](testkit::Source& s) {
        return StockDirectory{.time = time48(s),
                              .round_lot_size = u32(s),
                              .etp_leverage_factor = u32(s),
                              .locate = u16(s),
                              .tracking = u16(s),
                              .stock = text<8>(s),
                              .market_category = code<MarketCategory>(s),
                              .financial_status_indicator = code<FinancialStatus>(s),
                              .round_lots_only = code<YesNo>(s),
                              .issue_classification = code<IssueClassification>(s),
                              .issue_sub_type = text<2>(s),
                              .authenticity = code<Authenticity>(s),
                              .short_sale_threshold_indicator = code<YesNoOrBlank>(s),
                              .ipo_flag = code<YesNoOrBlank>(s),
                              .luld_reference_price_tier = code<LuldTier>(s),
                              .etp_flag = code<YesNoOrBlank>(s),
                              .inverse_indicator = code<YesNo>(s)};
    }};
}

DARKSTAR_PROPERTY(ItchReference, StockDirectoryRoundTrips, any_stock_directory(),
                  [](const StockDirectory& v) {
    return round_trips(v, decode_stock_directory);
})

TEST(ItchReference, StockDirectoryRejectsWrongSize) {
    expect_rejects(from(first_stock_directory), decode_stock_directory);
}

TEST(ItchReference, StockDirectoryRenders) {
    EXPECT_EQ(rendered(stock_directory),
              "StockDirectory locate=1 tracking=0 time=11234909357323 stock=\"A       \" "
              "market_category=N financial_status_indicator=\\x20 round_lot_size=100 "
              "round_lots_only=N issue_classification=C issue_sub_type=\"Z \" authenticity=P "
              "short_sale_threshold_indicator=N ipo_flag=\\x20 luld_reference_price_tier=1 "
              "etp_flag=N etp_leverage_factor=0 inverse_indicator=N");
}

// Every field differs from the others of its type, which shows a mix up between two of them
constexpr std::array<unsigned char, 39> built_distinct_stock_directory{
    0x52, 0x09, 0x29, 0x00, 0x06, 0x0A, 0x46, 0xFC, 0x7C, 0x68, 0x00, 0x58,
    0x59, 0x5A, 0x57, 0x20, 0x20, 0x20, 0x20, 0x51, 0x44, 0x00, 0x00, 0x00,
    0x64, 0x59, 0x43, 0x45, 0x4E, 0x54, 0x59, 0x4E, 0x32, 0x20, 0x00, 0x00,
    0x00, 0x03, 0x4E};

constexpr StockDirectory distinct_stock_directory{
    .time = DayNanos{11'300'000'000'000},
    .round_lot_size = 100,
    .etp_leverage_factor = 3,
    .locate = 2'345,
    .tracking = 6,
    .stock = {'X', 'Y', 'Z', 'W', ' ', ' ', ' ', ' '},
    .market_category = MarketCategory::nasdaq_global_select,
    .financial_status_indicator = FinancialStatus::deficient,
    .round_lots_only = YesNo::yes,
    .issue_classification = IssueClassification::common_stock,
    .issue_sub_type = {'E', 'N'},
    .authenticity = Authenticity::test,
    .short_sale_threshold_indicator = YesNoOrBlank::yes,
    .ipo_flag = YesNoOrBlank::no,
    .luld_reference_price_tier = LuldTier::tier_2,
    .etp_flag = YesNoOrBlank::not_available,
    .inverse_indicator = YesNo::no,
};

TEST(ItchReference, StockDirectoryWithDistinctFields) {
    EXPECT_EQ(decode_stock_directory(from(built_distinct_stock_directory)),
              distinct_stock_directory);
    EXPECT_EQ(encoded(distinct_stock_directory), from(built_distinct_stock_directory));
    EXPECT_EQ(rendered(distinct_stock_directory),
              "StockDirectory locate=2345 tracking=6 time=11300000000000 stock=\"XYZW    \" "
              "market_category=Q financial_status_indicator=D round_lot_size=100 round_lots_only=Y "
              "issue_classification=C issue_sub_type=\"EN\" authenticity=T "
              "short_sale_threshold_indicator=Y ipo_flag=N luld_reference_price_tier=2 "
              "etp_flag=\\x20 etp_leverage_factor=3 inverse_indicator=N");
}

constexpr std::array<unsigned char, 25> first_stock_trading_action{
    0x48, 0x00, 0x01, 0x00, 0x00, 0x0A, 0x37, 0xD4, 0xF9, 0x87, 0x1D, 0x41,
    0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x54, 0x20, 0x20, 0x20, 0x20,
    0x20};

// Agilent released for trading before the open, with no reason given
constexpr StockTradingAction stock_trading_action{
    .time = DayNanos{11'234'912'601'885},
    .locate = 1,
    .tracking = 0,
    .stock = {'A', ' ', ' ', ' ', ' ', ' ', ' ', ' '},
    .trading_state = TradingState::trading,
    .reserved = {' '},
    .reason = {' ', ' ', ' ', ' '},
};

TEST(ItchReference, StockTradingActionRealBytes) {
    EXPECT_EQ(decode_stock_trading_action(from(first_stock_trading_action)), stock_trading_action);
    EXPECT_EQ(encoded(stock_trading_action), from(first_stock_trading_action));
}

testkit::Gen<StockTradingAction> any_stock_trading_action() {
    return {[](testkit::Source& s) {
        return StockTradingAction{.time = time48(s),
                                  .locate = u16(s),
                                  .tracking = u16(s),
                                  .stock = text<8>(s),
                                  .trading_state = code<TradingState>(s),
                                  .reserved = text<1>(s),
                                  .reason = text<4>(s)};
    }};
}

DARKSTAR_PROPERTY(ItchReference, StockTradingActionRoundTrips, any_stock_trading_action(),
                  [](const StockTradingAction& v) {
    return round_trips(v, decode_stock_trading_action);
})

TEST(ItchReference, StockTradingActionRejectsWrongSize) {
    expect_rejects(from(first_stock_trading_action), decode_stock_trading_action);
}

TEST(ItchReference, StockTradingActionRenders) {
    EXPECT_EQ(rendered(stock_trading_action),
              "StockTradingAction locate=1 tracking=0 time=11234912601885 stock=\"A       \" "
              "trading_state=T reserved=\" \" reason=\"    \"");
}

constexpr std::array<unsigned char, 20> first_reg_sho_restriction{
    0x59, 0x00, 0x01, 0x00, 0x00, 0x0A, 0x37, 0xD4, 0xFA, 0xDC, 0xEA, 0x41,
    0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x30};

// Agilent with no short sale price test in place
constexpr RegShoRestriction reg_sho_restriction{
    .time = DayNanos{11'234'912'689'386},
    .locate = 1,
    .tracking = 0,
    .stock = {'A', ' ', ' ', ' ', ' ', ' ', ' ', ' '},
    .reg_sho_action = RegShoAction::no_price_test,
};

TEST(ItchReference, RegShoRestrictionRealBytes) {
    EXPECT_EQ(decode_reg_sho_restriction(from(first_reg_sho_restriction)), reg_sho_restriction);
    EXPECT_EQ(encoded(reg_sho_restriction), from(first_reg_sho_restriction));
}

testkit::Gen<RegShoRestriction> any_reg_sho_restriction() {
    return {[](testkit::Source& s) {
        return RegShoRestriction{.time = time48(s),
                                 .locate = u16(s),
                                 .tracking = u16(s),
                                 .stock = text<8>(s),
                                 .reg_sho_action = code<RegShoAction>(s)};
    }};
}

DARKSTAR_PROPERTY(ItchReference, RegShoRestrictionRoundTrips, any_reg_sho_restriction(),
                  [](const RegShoRestriction& v) {
    return round_trips(v, decode_reg_sho_restriction);
})

TEST(ItchReference, RegShoRestrictionRejectsWrongSize) {
    expect_rejects(from(first_reg_sho_restriction), decode_reg_sho_restriction);
}

TEST(ItchReference, RegShoRestrictionRenders) {
    EXPECT_EQ(rendered(reg_sho_restriction),
              "RegShoRestriction locate=1 tracking=0 time=11234912689386 stock=\"A       \" "
              "reg_sho_action=0");
}

constexpr std::array<unsigned char, 26> first_market_participant_position{
    0x4C, 0x09, 0x9A, 0x00, 0x00, 0x0A, 0x3A, 0x63, 0xE5, 0xD7, 0x8D, 0x47,
    0x54, 0x53, 0x4D, 0x45, 0x4E, 0x4F, 0x42, 0x20, 0x20, 0x20, 0x20, 0x59,
    0x4E, 0x41};

// GTSM as the primary market maker in ENOB, quoting normally
constexpr MarketParticipantPosition market_participant_position{
    .time = DayNanos{11'245'900'388'237},
    .locate = 2'458,
    .tracking = 0,
    .mpid = {'G', 'T', 'S', 'M'},
    .stock = {'E', 'N', 'O', 'B', ' ', ' ', ' ', ' '},
    .primary_market_maker = YesNo::yes,
    .market_maker_mode = MarketMakerMode::normal,
    .market_participant_state = ParticipantState::active,
};

TEST(ItchReference, MarketParticipantPositionRealBytes) {
    EXPECT_EQ(decode_market_participant_position(from(first_market_participant_position)),
              market_participant_position);
    EXPECT_EQ(encoded(market_participant_position), from(first_market_participant_position));
}

testkit::Gen<MarketParticipantPosition> any_market_participant_position() {
    return {[](testkit::Source& s) {
        return MarketParticipantPosition{.time = time48(s),
                                         .locate = u16(s),
                                         .tracking = u16(s),
                                         .mpid = text<4>(s),
                                         .stock = text<8>(s),
                                         .primary_market_maker = code<YesNo>(s),
                                         .market_maker_mode = code<MarketMakerMode>(s),
                                         .market_participant_state = code<ParticipantState>(s)};
    }};
}

DARKSTAR_PROPERTY(ItchReference, MarketParticipantPositionRoundTrips,
                  any_market_participant_position(), [](const MarketParticipantPosition& v) {
    return round_trips(v, decode_market_participant_position);
})

TEST(ItchReference, MarketParticipantPositionRejectsWrongSize) {
    expect_rejects(from(first_market_participant_position), decode_market_participant_position);
}

TEST(ItchReference, MarketParticipantPositionRenders) {
    EXPECT_EQ(rendered(market_participant_position),
              "MarketParticipantPosition locate=2458 tracking=0 time=11245900388237 mpid=\"GTSM\" "
              "stock=\"ENOB    \" primary_market_maker=Y market_maker_mode=N "
              "market_participant_state=A");
}

constexpr std::array<unsigned char, 35> first_mwcb_decline_level{
    0x56, 0x00, 0x00, 0x00, 0x00, 0x16, 0xEC, 0x46, 0x6A, 0x28, 0x27, 0x00,
    0x00, 0x00, 0x46, 0xE1, 0x34, 0x1E, 0x80, 0x00, 0x00, 0x00, 0x42, 0x4E,
    0x82, 0x3E, 0x40, 0x00, 0x00, 0x00, 0x3C, 0xF8, 0xC9, 0x9C, 0x00};

// Levels 7, 13 and 20 percent below the S&P 500's previous close of 3,273.40
constexpr MwcbDeclineLevel mwcb_decline_level{
    .time = DayNanos{25'204'049'455'143},
    .level_1 = Price8{304'426'000'000},
    .level_2 = Price8{284'785'000'000},
    .level_3 = Price8{261'872'000'000},
    .locate = 0,
    .tracking = 0,
};

TEST(ItchReference, MwcbDeclineLevelRealBytes) {
    EXPECT_EQ(decode_mwcb_decline_level(from(first_mwcb_decline_level)), mwcb_decline_level);
    EXPECT_EQ(encoded(mwcb_decline_level), from(first_mwcb_decline_level));
}

testkit::Gen<MwcbDeclineLevel> any_mwcb_decline_level() {
    return {[](testkit::Source& s) {
        return MwcbDeclineLevel{.time = time48(s),
                                .level_1 = price8(s),
                                .level_2 = price8(s),
                                .level_3 = price8(s),
                                .locate = u16(s),
                                .tracking = u16(s)};
    }};
}

DARKSTAR_PROPERTY(ItchReference, MwcbDeclineLevelRoundTrips, any_mwcb_decline_level(),
                  [](const MwcbDeclineLevel& v) {
    return round_trips(v, decode_mwcb_decline_level);
})

TEST(ItchReference, MwcbDeclineLevelRejectsWrongSize) {
    expect_rejects(from(first_mwcb_decline_level), decode_mwcb_decline_level);
}

TEST(ItchReference, MwcbDeclineLevelRenders) {
    EXPECT_EQ(rendered(mwcb_decline_level),
              "MwcbDeclineLevel locate=0 tracking=0 time=25204049455143 level_1=304426000000 "
              "level_2=284785000000 level_3=261872000000");
}

constexpr std::array<unsigned char, 12> built_mwcb_status{
    0x57, 0x00, 0x00, 0x00, 0x03, 0x22, 0x60, 0xFF, 0x92, 0x90, 0x00, 0x31};

constexpr MwcbStatus mwcb_status{
    .time = DayNanos{37'800'000'000'000},
    .locate = 0,
    .tracking = 3,
    .breached_level = BreachedLevel::level_1,
};

TEST(ItchReference, MwcbStatusFromTheTable) {
    EXPECT_EQ(decode_mwcb_status(from(built_mwcb_status)), mwcb_status);
    EXPECT_EQ(encoded(mwcb_status), from(built_mwcb_status));
}

testkit::Gen<MwcbStatus> any_mwcb_status() {
    return {[](testkit::Source& s) {
        return MwcbStatus{.time = time48(s),
                          .locate = u16(s),
                          .tracking = u16(s),
                          .breached_level = code<BreachedLevel>(s)};
    }};
}

DARKSTAR_PROPERTY(ItchReference, MwcbStatusRoundTrips, any_mwcb_status(), [](const MwcbStatus& v) {
    return round_trips(v, decode_mwcb_status);
})

TEST(ItchReference, MwcbStatusRejectsWrongSize) {
    expect_rejects(from(built_mwcb_status), decode_mwcb_status);
}

TEST(ItchReference, MwcbStatusRenders) {
    EXPECT_EQ(rendered(mwcb_status),
              "MwcbStatus locate=0 tracking=3 time=37800000000000 breached_level=1");
}

constexpr std::array<unsigned char, 28> first_ipo_quoting_period_update{
    0x4B, 0x00, 0x00, 0x00, 0x00, 0x1B, 0x97, 0xE1, 0xCA, 0x92, 0x8B, 0x42,
    0x44, 0x54, 0x58, 0x20, 0x20, 0x20, 0x20, 0x00, 0x00, 0x8E, 0xF8, 0x41,
    0x00, 0x02, 0xE6, 0x30};

// Black Diamond Therapeutics' IPO, released for quotation at 10:10 at $19.00
constexpr IpoQuotingPeriodUpdate ipo_quoting_period_update{
    .time = DayNanos{30'339'142'161'035},
    .ipo_price = Price{190'000},
    .ipo_quotation_release_time = 36'600,
    .locate = 0,
    .tracking = 0,
    .stock = {'B', 'D', 'T', 'X', ' ', ' ', ' ', ' '},
    .ipo_quotation_release_qualifier = ReleaseQualifier::anticipated,
};

TEST(ItchReference, IpoQuotingPeriodUpdateRealBytes) {
    EXPECT_EQ(decode_ipo_quoting_period_update(from(first_ipo_quoting_period_update)),
              ipo_quoting_period_update);
    EXPECT_EQ(encoded(ipo_quoting_period_update), from(first_ipo_quoting_period_update));
}

testkit::Gen<IpoQuotingPeriodUpdate> any_ipo_quoting_period_update() {
    return {[](testkit::Source& s) {
        return IpoQuotingPeriodUpdate{.time = time48(s),
                                      .ipo_price = price4(s),
                                      .ipo_quotation_release_time = u32(s),
                                      .locate = u16(s),
                                      .tracking = u16(s),
                                      .stock = text<8>(s),
                                      .ipo_quotation_release_qualifier = code<ReleaseQualifier>(s)};
    }};
}

DARKSTAR_PROPERTY(ItchReference, IpoQuotingPeriodUpdateRoundTrips, any_ipo_quoting_period_update(),
                  [](const IpoQuotingPeriodUpdate& v) {
    return round_trips(v, decode_ipo_quoting_period_update);
})

TEST(ItchReference, IpoQuotingPeriodUpdateRejectsWrongSize) {
    expect_rejects(from(first_ipo_quoting_period_update), decode_ipo_quoting_period_update);
}

TEST(ItchReference, IpoQuotingPeriodUpdateRenders) {
    EXPECT_EQ(rendered(ipo_quoting_period_update),
              "IpoQuotingPeriodUpdate locate=0 tracking=0 time=30339142161035 stock=\"BDTX    \" "
              "ipo_quotation_release_time=36600 ipo_quotation_release_qualifier=A "
              "ipo_price=190000");
}

constexpr std::array<unsigned char, 35> first_luld_auction_collar{
    0x4A, 0x08, 0x84, 0x00, 0x00, 0x1F, 0xC9, 0x67, 0xC1, 0x79, 0x70, 0x44,
    0x54, 0x53, 0x53, 0x20, 0x20, 0x20, 0x20, 0x00, 0x00, 0x9A, 0x4C, 0x00,
    0x00, 0xA2, 0x1C, 0x00, 0x00, 0x42, 0x04, 0x00, 0x00, 0x00, 0x00};

// DTSS paused, its reopening auction collared around a $3.95 reference price
constexpr LuldAuctionCollar luld_auction_collar{
    .time = DayNanos{34'949'889'620'336},
    .auction_collar_reference_price = Price{39'500},
    .upper_auction_collar_price = Price{41'500},
    .lower_auction_collar_price = Price{16'900},
    .auction_collar_extension = 0,
    .locate = 2'180,
    .tracking = 0,
    .stock = {'D', 'T', 'S', 'S', ' ', ' ', ' ', ' '},
};

TEST(ItchReference, LuldAuctionCollarRealBytes) {
    EXPECT_EQ(decode_luld_auction_collar(from(first_luld_auction_collar)), luld_auction_collar);
    EXPECT_EQ(encoded(luld_auction_collar), from(first_luld_auction_collar));
}

testkit::Gen<LuldAuctionCollar> any_luld_auction_collar() {
    return {[](testkit::Source& s) {
        return LuldAuctionCollar{.time = time48(s),
                                 .auction_collar_reference_price = price4(s),
                                 .upper_auction_collar_price = price4(s),
                                 .lower_auction_collar_price = price4(s),
                                 .auction_collar_extension = u32(s),
                                 .locate = u16(s),
                                 .tracking = u16(s),
                                 .stock = text<8>(s)};
    }};
}

DARKSTAR_PROPERTY(ItchReference, LuldAuctionCollarRoundTrips, any_luld_auction_collar(),
                  [](const LuldAuctionCollar& v) {
    return round_trips(v, decode_luld_auction_collar);
})

TEST(ItchReference, LuldAuctionCollarRejectsWrongSize) {
    expect_rejects(from(first_luld_auction_collar), decode_luld_auction_collar);
}

TEST(ItchReference, LuldAuctionCollarRenders) {
    EXPECT_EQ(rendered(luld_auction_collar),
              "LuldAuctionCollar locate=2180 tracking=0 time=34949889620336 stock=\"DTSS    \" "
              "auction_collar_reference_price=39500 upper_auction_collar_price=41500 "
              "lower_auction_collar_price=16900 auction_collar_extension=0");
}

constexpr std::array<unsigned char, 21> built_operational_halt{
    0x68, 0x00, 0x07, 0x00, 0x01, 0x20, 0xBD, 0xE7, 0x36, 0x40, 0x00, 0x41,
    0x41, 0x50, 0x4C, 0x20, 0x20, 0x20, 0x20, 0x51, 0x48};

constexpr OperationalHalt operational_halt{
    .time = DayNanos{36'000'000'000'000},
    .locate = 7,
    .tracking = 1,
    .stock = {'A', 'A', 'P', 'L', ' ', ' ', ' ', ' '},
    .market_code = MarketCode::nasdaq,
    .operational_halt_action = HaltAction::halted,
};

TEST(ItchReference, OperationalHaltFromTheTable) {
    EXPECT_EQ(decode_operational_halt(from(built_operational_halt)), operational_halt);
    EXPECT_EQ(encoded(operational_halt), from(built_operational_halt));
}

testkit::Gen<OperationalHalt> any_operational_halt() {
    return {[](testkit::Source& s) {
        return OperationalHalt{.time = time48(s),
                               .locate = u16(s),
                               .tracking = u16(s),
                               .stock = text<8>(s),
                               .market_code = code<MarketCode>(s),
                               .operational_halt_action = code<HaltAction>(s)};
    }};
}

DARKSTAR_PROPERTY(ItchReference, OperationalHaltRoundTrips, any_operational_halt(),
                  [](const OperationalHalt& v) {
    return round_trips(v, decode_operational_halt);
})

TEST(ItchReference, OperationalHaltRejectsWrongSize) {
    expect_rejects(from(built_operational_halt), decode_operational_halt);
}

TEST(ItchReference, OperationalHaltRenders) {
    EXPECT_EQ(rendered(operational_halt),
              "OperationalHalt locate=7 tracking=1 time=36000000000000 stock=\"AAPL    \" "
              "market_code=Q operational_halt_action=H");
}

constexpr std::array<unsigned char, 50> first_net_order_imbalance{
    0x49, 0x0F, 0x50, 0x00, 0x00, 0x1E, 0xFE, 0xDE, 0x55, 0x98, 0x49, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x03, 0x29, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x4E, 0x49, 0x41, 0x52, 0x54, 0x20, 0x20, 0x20, 0x20,
    0x00, 0x08, 0x4D, 0x00, 0x00, 0x08, 0x4D, 0x00, 0x00, 0x08, 0x4D, 0x00,
    0x4F, 0x4C};

// The first opening imbalance message, for IART at 9:28
constexpr NetOrderImbalance net_order_imbalance{
    .time = DayNanos{34'080'000'677'961},
    .paired_shares = 809,
    .imbalance_shares = 0,
    .far_price = Price{544'000},
    .near_price = Price{544'000},
    .current_reference_price = Price{544'000},
    .locate = 3'920,
    .tracking = 0,
    .imbalance_direction = ImbalanceDirection::none,
    .stock = {'I', 'A', 'R', 'T', ' ', ' ', ' ', ' '},
    .cross_type = ImbalanceCrossType::opening,
    .price_variation_indicator = PriceVariation::less_than_1_percent,
};

TEST(ItchReference, NetOrderImbalanceRealBytes) {
    EXPECT_EQ(decode_net_order_imbalance(from(first_net_order_imbalance)), net_order_imbalance);
    EXPECT_EQ(encoded(net_order_imbalance), from(first_net_order_imbalance));
}

testkit::Gen<NetOrderImbalance> any_net_order_imbalance() {
    return {[](testkit::Source& s) {
        return NetOrderImbalance{.time = time48(s),
                                 .paired_shares = u64(s),
                                 .imbalance_shares = u64(s),
                                 .far_price = price4(s),
                                 .near_price = price4(s),
                                 .current_reference_price = price4(s),
                                 .locate = u16(s),
                                 .tracking = u16(s),
                                 .imbalance_direction = code<ImbalanceDirection>(s),
                                 .stock = text<8>(s),
                                 .cross_type = code<ImbalanceCrossType>(s),
                                 .price_variation_indicator = code<PriceVariation>(s)};
    }};
}

DARKSTAR_PROPERTY(ItchReference, NetOrderImbalanceRoundTrips, any_net_order_imbalance(),
                  [](const NetOrderImbalance& v) {
    return round_trips(v, decode_net_order_imbalance);
})

TEST(ItchReference, NetOrderImbalanceRejectsWrongSize) {
    expect_rejects(from(first_net_order_imbalance), decode_net_order_imbalance);
}

TEST(ItchReference, NetOrderImbalanceRenders) {
    EXPECT_EQ(rendered(net_order_imbalance),
              "NetOrderImbalance locate=3920 tracking=0 time=34080000677961 paired_shares=809 "
              "imbalance_shares=0 imbalance_direction=N stock=\"IART    \" far_price=544000 "
              "near_price=544000 current_reference_price=544000 cross_type=O "
              "price_variation_indicator=L");
}

// AESE in the opening imbalance, with every price and share count different
constexpr std::array<unsigned char, 50> first_distinct_net_order_imbalance{
    0x49, 0x00, 0x89, 0x00, 0x00, 0x1E, 0xFE, 0xDE, 0x9B, 0xEE, 0xA6, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xA1, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0xFD, 0x42, 0x41, 0x45, 0x53, 0x45, 0x20, 0x20, 0x20, 0x20,
    0x00, 0x00, 0x70, 0xE4, 0x00, 0x00, 0x6A, 0xA4, 0x00, 0x00, 0x64, 0xC8,
    0x4F, 0x35};

constexpr NetOrderImbalance distinct_net_order_imbalance{
    .time = DayNanos{34'080'005'287'590},
    .paired_shares = 161,
    .imbalance_shares = 253,
    .far_price = Price{28'900},
    .near_price = Price{27'300},
    .current_reference_price = Price{25'800},
    .locate = 137,
    .tracking = 0,
    .imbalance_direction = ImbalanceDirection::buy,
    .stock = {'A', 'E', 'S', 'E', ' ', ' ', ' ', ' '},
    .cross_type = ImbalanceCrossType::opening,
    .price_variation_indicator = PriceVariation::from_5_percent,
};

TEST(ItchReference, NetOrderImbalanceWithDistinctPrices) {
    EXPECT_EQ(decode_net_order_imbalance(from(first_distinct_net_order_imbalance)),
              distinct_net_order_imbalance);
    EXPECT_EQ(encoded(distinct_net_order_imbalance), from(first_distinct_net_order_imbalance));
}

constexpr std::array<unsigned char, 20> built_retail_price_improvement{
    0x4E, 0x00, 0x0C, 0x00, 0x00, 0x1F, 0x60, 0xA8, 0x3E, 0xA8, 0x00, 0x4D,
    0x53, 0x46, 0x54, 0x20, 0x20, 0x20, 0x20, 0x41};

constexpr RetailPriceImprovement retail_price_improvement{
    .time = DayNanos{34'500'000'000'000},
    .locate = 12,
    .tracking = 0,
    .stock = {'M', 'S', 'F', 'T', ' ', ' ', ' ', ' '},
    .interest_flag = InterestFlag::both,
};

TEST(ItchReference, RetailPriceImprovementFromTheTable) {
    EXPECT_EQ(decode_retail_price_improvement(from(built_retail_price_improvement)),
              retail_price_improvement);
    EXPECT_EQ(encoded(retail_price_improvement), from(built_retail_price_improvement));
}

testkit::Gen<RetailPriceImprovement> any_retail_price_improvement() {
    return {[](testkit::Source& s) {
        return RetailPriceImprovement{.time = time48(s),
                                      .locate = u16(s),
                                      .tracking = u16(s),
                                      .stock = text<8>(s),
                                      .interest_flag = code<InterestFlag>(s)};
    }};
}

DARKSTAR_PROPERTY(ItchReference, RetailPriceImprovementRoundTrips, any_retail_price_improvement(),
                  [](const RetailPriceImprovement& v) {
    return round_trips(v, decode_retail_price_improvement);
})

TEST(ItchReference, RetailPriceImprovementRejectsWrongSize) {
    expect_rejects(from(built_retail_price_improvement), decode_retail_price_improvement);
}

TEST(ItchReference, RetailPriceImprovementRenders) {
    EXPECT_EQ(rendered(retail_price_improvement),
              "RetailPriceImprovement locate=12 tracking=0 time=34500000000000 stock=\"MSFT    \" "
              "interest_flag=A");
}

constexpr std::array<unsigned char, 48> built_direct_listing_price_discovery{
    0x4F, 0x00, 0x15, 0x00, 0x00, 0x20, 0xBD, 0xE7, 0x36, 0x40, 0x00, 0x5A,
    0x58, 0x59, 0x5A, 0x20, 0x20, 0x20, 0x20, 0x59, 0x00, 0x01, 0x38, 0x80,
    0x00, 0x02, 0xBF, 0x20, 0x00, 0x01, 0x9A, 0x28, 0x00, 0x00, 0x20, 0xBD,
    0xAB, 0x9B, 0x76, 0x00, 0x00, 0x01, 0x71, 0x24, 0x00, 0x01, 0xC3, 0x2C};

constexpr DirectListingPriceDiscovery direct_listing_price_discovery{
    .time = DayNanos{36'000'000'000'000},
    .minimum_allowable_price = Price{80'000},
    .maximum_allowable_price = Price{180'000},
    .near_execution_price = Price{105'000},
    .near_execution_time = 35'999'000'000'000,
    .lower_price_range_collar = Price{94'500},
    .upper_price_range_collar = Price{115'500},
    .locate = 21,
    .tracking = 0,
    .stock = {'Z', 'X', 'Y', 'Z', ' ', ' ', ' ', ' '},
    .open_eligibility_status = YesNo::yes,
};

TEST(ItchReference, DirectListingPriceDiscoveryFromTheTable) {
    EXPECT_EQ(decode_direct_listing_price_discovery(from(built_direct_listing_price_discovery)),
              direct_listing_price_discovery);
    EXPECT_EQ(encoded(direct_listing_price_discovery), from(built_direct_listing_price_discovery));
}

testkit::Gen<DirectListingPriceDiscovery> any_direct_listing_price_discovery() {
    return {[](testkit::Source& s) {
        return DirectListingPriceDiscovery{.time = time48(s),
                                           .minimum_allowable_price = price4(s),
                                           .maximum_allowable_price = price4(s),
                                           .near_execution_price = price4(s),
                                           .near_execution_time = u64(s),
                                           .lower_price_range_collar = price4(s),
                                           .upper_price_range_collar = price4(s),
                                           .locate = u16(s),
                                           .tracking = u16(s),
                                           .stock = text<8>(s),
                                           .open_eligibility_status = code<YesNo>(s)};
    }};
}

DARKSTAR_PROPERTY(ItchReference, DirectListingPriceDiscoveryRoundTrips,
                  any_direct_listing_price_discovery(), [](const DirectListingPriceDiscovery& v) {
    return round_trips(v, decode_direct_listing_price_discovery);
})

TEST(ItchReference, DirectListingPriceDiscoveryRejectsWrongSize) {
    expect_rejects(from(built_direct_listing_price_discovery),
                   decode_direct_listing_price_discovery);
}

TEST(ItchReference, DirectListingPriceDiscoveryRenders) {
    EXPECT_EQ(rendered(direct_listing_price_discovery),
              "DirectListingPriceDiscovery locate=21 tracking=0 time=36000000000000 "
              "stock=\"ZXYZ    \" open_eligibility_status=Y minimum_allowable_price=80000 "
              "maximum_allowable_price=180000 near_execution_price=105000 "
              "near_execution_time=35999000000000 lower_price_range_collar=94500 "
              "upper_price_range_collar=115500");
}

TEST(ItchReference, CodesDefineExactlyTheSpecificationsValues) {
    EXPECT_EQ(defined_bytes<EventCode>(), "CEMOQS");
    EXPECT_EQ(defined_bytes<MarketCategory>(), " AGNPQSVZ");
    EXPECT_EQ(defined_bytes<FinancialStatus>(), " CDEGHJKNQS");
    EXPECT_EQ(defined_bytes<YesNo>(), "NY");
    EXPECT_EQ(defined_bytes<YesNoOrBlank>(), " NY");
    EXPECT_EQ(defined_bytes<IssueClassification>(), "ABCFILNOPQRSTUVW");
    EXPECT_EQ(defined_bytes<Authenticity>(), "PT");
    EXPECT_EQ(defined_bytes<LuldTier>(), " 12");
    EXPECT_EQ(defined_bytes<TradingState>(), "HPQT");
    EXPECT_EQ(defined_bytes<RegShoAction>(), "012");
    EXPECT_EQ(defined_bytes<MarketMakerMode>(), "LNPRS");
    EXPECT_EQ(defined_bytes<ParticipantState>(), "ADESW");
    EXPECT_EQ(defined_bytes<BreachedLevel>(), "123");
    EXPECT_EQ(defined_bytes<ReleaseQualifier>(), "AC");
    EXPECT_EQ(defined_bytes<MarketCode>(), "BQX");
    EXPECT_EQ(defined_bytes<HaltAction>(), "HT");
    EXPECT_EQ(defined_bytes<ImbalanceDirection>(), "BNOPS");
    EXPECT_EQ(defined_bytes<ImbalanceCrossType>(), "ACHO");
    EXPECT_EQ(defined_bytes<PriceVariation>(), " 123456789ABCL");
    EXPECT_EQ(defined_bytes<InterestFlag>(), "ABNS");
}

// Exact arrays rather than C strings let a NUL inside a code reach the check
template <std::size_t N>
std::array<char, N - 1> chars(const char (&text)[N]) {
    std::array<char, N - 1> out{};
    std::ranges::copy_n(text, N - 1, out.begin());
    return out;
}

TEST(ItchReference, TextCodesMatchTheSpecification) {
    for (const auto& reason :
         {chars("T1  "), chars("T2  "), chars("T5  "), chars("T6  "), chars("T8  "), chars("T12 "),
          chars("H4  "), chars("H9  "), chars("H10 "), chars("H11 "), chars("O1  "), chars("LUDP"),
          chars("LUDS"), chars("MWC1"), chars("MWC2"), chars("MWC3"), chars("MWC0"), chars("IPO1"),
          chars("M1  "), chars("M2  "), chars("T3  "), chars("T7  "), chars("R4  "), chars("R9  "),
          chars("C3  "), chars("C4  "), chars("C9  "), chars("C11 "), chars("MWCQ"), chars("R1  "),
          chars("R2  "), chars("IPOQ"), chars("IPOE"), chars("    ")}) {
        EXPECT_TRUE(is_trading_action_reason(reason)) << std::string_view(reason.data(), 4);
    }
    for (const auto& reason : {chars("T4  "), chars("t1  "), chars(" T1 "), chars("LUD "),
                               chars("T1\0\0"), chars("\0\0\0\0")}) {
        EXPECT_FALSE(is_trading_action_reason(reason)) << std::string_view(reason.data(), 4);
    }
    for (const auto& sub_type :
         {chars("A "), chars("AI"), chars("B "), chars("C "), chars("CB"), chars("CF"), chars("CL"),
          chars("CM"), chars("CO"), chars("CT"), chars("CU"), chars("CW"), chars("D "), chars("E "),
          chars("EG"), chars("EI"), chars("EM"), chars("EN"), chars("EU"), chars("F "), chars("FI"),
          chars("FL"), chars("G "), chars("I "), chars("IR"), chars("IW"), chars("IX"), chars("J "),
          chars("L "), chars("LL"), chars("M "), chars("MF"), chars("ML"), chars("MT"), chars("N "),
          chars("O "), chars("P "), chars("PP"), chars("PU"), chars("Q "), chars("R "), chars("RC"),
          chars("RF"), chars("RT"), chars("RU"), chars("S "), chars("SC"), chars("SI"), chars("T "),
          chars("TC"), chars("TU"), chars("U "), chars("V "), chars("W "), chars("WC"), chars("X "),
          chars("Y "), chars("Z ")}) {
        EXPECT_TRUE(is_issue_sub_type(sub_type)) << std::string_view(sub_type.data(), 2);
    }
    for (const auto& sub_type :
         {chars("AA"), chars(" A"), chars("a "), chars("Z\0"), chars("\0\0")}) {
        EXPECT_FALSE(is_issue_sub_type(sub_type)) << std::string_view(sub_type.data(), 2);
    }
}

TEST(ItchReference, EachStructKnowsItsTypeAndLength) {
    static_assert(SystemEvent::type == ItchType::system_event && SystemEvent::bytes == 12);
    static_assert(StockDirectory::type == ItchType::stock_directory && StockDirectory::bytes == 39);
    static_assert(StockTradingAction::type == ItchType::stock_trading_action &&
                  StockTradingAction::bytes == 25);
    static_assert(RegShoRestriction::type == ItchType::reg_sho_restriction &&
                  RegShoRestriction::bytes == 20);
    static_assert(MarketParticipantPosition::type == ItchType::market_participant_position &&
                  MarketParticipantPosition::bytes == 26);
    static_assert(MwcbDeclineLevel::type == ItchType::mwcb_decline_level &&
                  MwcbDeclineLevel::bytes == 35);
    static_assert(MwcbStatus::type == ItchType::mwcb_status && MwcbStatus::bytes == 12);
    static_assert(IpoQuotingPeriodUpdate::type == ItchType::ipo_quoting_period_update &&
                  IpoQuotingPeriodUpdate::bytes == 28);
    static_assert(LuldAuctionCollar::type == ItchType::luld_auction_collar &&
                  LuldAuctionCollar::bytes == 35);
    static_assert(OperationalHalt::type == ItchType::operational_halt &&
                  OperationalHalt::bytes == 21);
    static_assert(NetOrderImbalance::type == ItchType::net_order_imbalance &&
                  NetOrderImbalance::bytes == 50);
    static_assert(RetailPriceImprovement::type == ItchType::retail_price_improvement &&
                  RetailPriceImprovement::bytes == 20);
    static_assert(DirectListingPriceDiscovery::type == ItchType::direct_listing_price_discovery &&
                  DirectListingPriceDiscovery::bytes == 48);
}

}  // namespace
}  // namespace darkstar::messages::itch
