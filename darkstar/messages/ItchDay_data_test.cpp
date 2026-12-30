// The whole replayed day through the day reader and dispatch, from the file on this machine
#include "darkstar/messages/DayReader.h"
#include "darkstar/messages/Itch.h"

#include <gtest/gtest.h>

#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include <fcntl.h>
#include <unistd.h>

namespace darkstar::messages::itch {
namespace {

// Every coded field of each type, one overload per type so a new type cannot be left unchecked
bool defined(const SystemEvent& m) { return is_defined(m.event_code); }
bool defined(const StockDirectory& m) {
    return is_defined(m.market_category) && is_defined(m.financial_status_indicator) &&
           is_defined(m.round_lots_only) && is_defined(m.issue_classification) &&
           is_issue_sub_type(m.issue_sub_type) && is_defined(m.authenticity) &&
           is_defined(m.short_sale_threshold_indicator) && is_defined(m.ipo_flag) &&
           is_defined(m.luld_reference_price_tier) && is_defined(m.etp_flag) &&
           is_defined(m.inverse_indicator);
}
bool defined(const StockTradingAction& m) {
    return is_defined(m.trading_state) && is_trading_action_reason(m.reason);
}
bool defined(const RegShoRestriction& m) { return is_defined(m.reg_sho_action); }
bool defined(const MarketParticipantPosition& m) {
    return is_defined(m.primary_market_maker) && is_defined(m.market_maker_mode) &&
           is_defined(m.market_participant_state);
}
bool defined(const MwcbDeclineLevel&) { return true; }
bool defined(const MwcbStatus& m) { return is_defined(m.breached_level); }
bool defined(const IpoQuotingPeriodUpdate& m) {
    return is_defined(m.ipo_quotation_release_qualifier);
}
bool defined(const LuldAuctionCollar&) { return true; }
bool defined(const OperationalHalt& m) {
    return is_defined(m.market_code) && is_defined(m.operational_halt_action);
}
bool defined(const AddOrder& m) { return is_defined(m.side); }
bool defined(const AddOrderMpid& m) { return is_defined(m.side); }
bool defined(const OrderExecuted&) { return true; }
bool defined(const OrderExecutedWithPrice& m) { return is_defined(m.printable); }
bool defined(const OrderCancel&) { return true; }
bool defined(const OrderDelete&) { return true; }
bool defined(const OrderReplace&) { return true; }
bool defined(const Trade& m) { return is_defined(m.side); }
bool defined(const CrossTrade& m) { return is_defined(m.cross_type); }
bool defined(const BrokenTrade&) { return true; }
bool defined(const NetOrderImbalance& m) {
    return is_defined(m.imbalance_direction) && is_defined(m.cross_type) &&
           is_defined(m.price_variation_indicator);
}
bool defined(const RetailPriceImprovement& m) { return is_defined(m.interest_flag); }
bool defined(const DirectListingPriceDiscovery& m) { return is_defined(m.open_eligibility_status); }

// The spec sends these with locate 0, and every other message names a stock listed earlier
template <class Message>
constexpr bool market_wide = std::is_same_v<Message, SystemEvent> ||
                             std::is_same_v<Message, MwcbDeclineLevel> ||
                             std::is_same_v<Message, MwcbStatus> ||
                             std::is_same_v<Message, IpoQuotingPeriodUpdate>;

struct DayCheck {
    std::array<std::uint64_t, 256> count{};
    std::array<std::uint64_t, 256> undefined{};
    std::array<std::uint64_t, 256> bad_locate{};
    std::uint64_t backwards = 0;
    DayNanos last{};
    std::array<bool, 65'536> listed{};
    template <class Message>
    void on(const Message& message) {
        const auto type = static_cast<unsigned char>(Message::type);
        ++count[type];
        undefined[type] += defined(message) ? 0 : 1;
        if constexpr (std::is_same_v<Message, StockDirectory>) {
            listed[message.locate] = true;
        }
        const bool locate_ok = market_wide<Message> ? message.locate == 0 : listed[message.locate];
        bad_locate[type] += locate_ok ? 0 : 1;
        backwards += message.time < last ? 1 : 0;
        last = message.time;
    }
};

// Each type's count on 30 January 2020, from a scan of the whole file
constexpr std::array<std::pair<char, std::uint64_t>, 23> day_counts{{
    {'S', 6},         {'R', 8'916},       {'H', 8'921},       {'Y', 9'068},
    {'L', 216'802},   {'V', 1},           {'W', 0},           {'K', 2},
    {'J', 5},         {'h', 0},           {'A', 184'735'355}, {'F', 1'875'350},
    {'E', 8'415'610}, {'C', 139'474},     {'X', 4'990'972},   {'D', 180'285'101},
    {'U', 36'777'372}, {'P', 1'779'727},  {'Q', 17'835},      {'B', 0},
    {'I', 4'025'192}, {'N', 0},           {'O', 0},
}};

// Opened read only: the seam's files open for appending, and this one must never change
TEST(ItchDay, TheWholeDayParses) {
    const std::string path = std::string(DARKSTAR_DATA_DIR) + "/itch/01302020.NASDAQ_ITCH50";
    const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
    const int open_error = errno;
    if (fd < 0 && open_error == ENOENT) {
        GTEST_SKIP() << "no day file at " << path;
    }
    ASSERT_GE(fd, 0) << "cannot open " << path << ", errno " << open_error;
    const auto reader = std::make_unique<DayReader>();
    const auto check = std::make_unique<DayCheck>();
    std::array<std::uint64_t, 4> results{};
    std::vector<std::byte> chunk(std::size_t{1} << 20);
    bool read_failed = false;
    for (;;) {
        const ssize_t got = ::read(fd, chunk.data(), chunk.size());
        if (got < 0 && errno == EINTR) {
            continue;
        }
        if (got <= 0) {
            read_failed = got < 0;
            break;
        }
        reader->feed(std::span(chunk).first(static_cast<std::size_t>(got)),
                     [&](std::span<const std::byte> message) {
                         ++results[static_cast<std::size_t>(dispatch_itch(message, *check))];
                     });
    }
    ::close(fd);
    ASSERT_FALSE(read_failed);
    EXPECT_FALSE(reader->failed());
    EXPECT_EQ(reader->pending(), 0U);
    EXPECT_EQ(reader->messages(), 423'285'709U);
    EXPECT_EQ(results[static_cast<std::size_t>(Dispatch::handled)], 423'285'709U);
    EXPECT_EQ(results[static_cast<std::size_t>(Dispatch::unhandled)], 0U);
    EXPECT_EQ(results[static_cast<std::size_t>(Dispatch::unknown_type)], 0U);
    EXPECT_EQ(results[static_cast<std::size_t>(Dispatch::bad_size)], 0U);
    EXPECT_EQ(check->backwards, 0U);
    for (const auto& [type, expected] : day_counts) {
        const auto t = static_cast<unsigned char>(type);
        EXPECT_EQ(check->count[t], expected) << type;
        EXPECT_EQ(check->undefined[t], 0U) << type;
        EXPECT_EQ(check->bad_locate[t], 0U) << type;
    }
}

}  // namespace
}  // namespace darkstar::messages::itch
