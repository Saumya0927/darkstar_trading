#pragma once

#include "darkstar/messages/Fields.h"
#include "darkstar/messages/Itch.h"
#include "darkstar/messages/Types.h"
#include "darkstar/platform/Assert.h"
#include "darkstar/platform/Random.h"
#include "darkstar/venue/Slots.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <map>
#include <optional>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

namespace darkstar::venue {

struct DayShape {
    std::uint16_t stocks = 4;
    // Changes to the books, most of them one message and some an arriving order of several
    std::size_t changes = 1'000;
};

// Makes up a trading day that could have happened, as the bytes of a day file. It keeps its own
// simple books, so every message names an order that is there and no open stock's book crosses
class DayMaker {
public:
    DayMaker(std::uint64_t seed, const DayShape& shape)
        : seed_(seed), shape_(shape), stocks_(shape.stocks) {
        if (shape.stocks < 2 || shape.changes < 16) {
            platform::assertion_failed("a generated day has 2 stocks and 16 changes or more",
                                       __FILE__, __LINE__);
        }
    }

    [[nodiscard]] std::vector<std::byte> make() {
        open_the_day();
        const std::size_t halt = 1 + below(shape_.changes / 2);
        const std::size_t resume = halt + shape_.changes / 8;
        const std::size_t reopen = resume + 3;
        for (std::size_t i = 0; i < shape_.changes; ++i) {
            if (i == halt) {
                state(0, itch::TradingState::halted);
            } else if (i == resume) {
                cross(0);
                state(0, itch::TradingState::quotation_only);
                state(0, itch::TradingState::trading);
            } else if (i == reopen) {
                // The file says a stock trades a little before its reopening auction
                auction(0, itch::CrossType::halted_or_ipo);
            }
            // Until the auction the halted stock's book stays as it is
            const std::uint64_t first = i >= resume && i < reopen ? 1 : 0;
            change(first + below(shape_.stocks - first));
        }
        close_the_day();
        return std::move(file_);
    }

private:
    struct Order {
        std::uint64_t ref;
        std::uint32_t shares;
    };
    // By price with the best first, so a bid's key is its price made negative
    using Side = std::map<std::int64_t, std::vector<Order>>;
    struct Stock {
        std::array<Side, 2> sides;
        bool trading = false;
    };
    struct Place {
        std::size_t side;
        std::int64_t key;
        std::size_t at;
    };

    static constexpr std::uint64_t second = 1'000'000'000;
    static constexpr std::int64_t cent = 100;

    std::uint64_t below(std::uint64_t bound) {
        return platform::below(
            platform::draw(seed_, platform::Stream::market_data, 0, draws_++), bound);
    }
    bool one_in(std::uint64_t n) { return below(n) == 0; }

    static std::uint16_t locate(std::size_t stock) { return static_cast<std::uint16_t>(stock + 1); }
    static messages::Symbol symbol(std::size_t stock) {
        return {'S', static_cast<char>('A' + stock % 26), static_cast<char>('A' + stock / 26 % 26),
                ' ', ' ', ' ', ' ', ' '};
    }
    static itch::Side code(std::size_t side) {
        return side == 0 ? itch::Side::buy : itch::Side::sell;
    }
    static std::int64_t price_of(std::size_t side, std::int64_t key) {
        return side == 0 ? -key : key;
    }

    template <class Message>
    void write(const Message& message) {
        const std::size_t at = file_.size();
        file_.resize(at + 2 + Message::bytes);
        const std::span<std::byte> out = std::span(file_).subspan(at);
        messages::write(out, messages::BigEndian<std::uint16_t, 0>{}, Message::bytes);
        encode(message, out.subspan<2, Message::bytes>());
    }

    // One change in three happens in the same nanosecond as the one before it
    void pass_time() { time_.value += one_in(3) ? 0 : 1 + below(1'000'000); }
    void wait_until(std::uint64_t hour, std::uint64_t minute) {
        time_.value = std::max(time_.value, (hour * 60 + minute) * 60 * second);
    }

    void event(itch::EventCode code) {
        write(itch::SystemEvent{.time = time_, .locate = 0, .tracking = 0, .event_code = code});
    }

    void state(std::size_t stock, itch::TradingState state) {
        stocks_[stock].trading = state == itch::TradingState::trading;
        write(itch::StockTradingAction{.time = time_, .locate = locate(stock), .tracking = 1,
                                       .stock = symbol(stock), .trading_state = state,
                                       .reserved = {' '}, .reason = {' ', ' ', ' ', ' '}});
    }

    void open_the_day() {
        wait_until(3, 0);
        event(itch::EventCode::start_of_messages);
        for (std::size_t stock = 0; stock < shape_.stocks; ++stock) {
            pass_time();
            write(itch::StockDirectory{
                .time = time_, .round_lot_size = 100, .etp_leverage_factor = 0,
                .locate = locate(stock), .tracking = 0, .stock = symbol(stock),
                .market_category = itch::MarketCategory::nasdaq_global_select,
                .financial_status_indicator = itch::FinancialStatus::normal,
                .round_lots_only = messages::YesNo::no,
                .issue_classification = itch::IssueClassification::common_stock,
                .issue_sub_type = {'Z', ' '}, .authenticity = itch::Authenticity::live,
                .short_sale_threshold_indicator = itch::YesNoOrBlank::no,
                .ipo_flag = itch::YesNoOrBlank::no,
                .luld_reference_price_tier = itch::LuldTier::tier_1,
                .etp_flag = itch::YesNoOrBlank::no, .inverse_indicator = messages::YesNo::no});
            state(stock, itch::TradingState::trading);
        }
        wait_until(4, 0);
        event(itch::EventCode::start_of_system_hours);
        for (std::size_t i = 0; i < std::size_t{10} * shape_.stocks; ++i) {
            pass_time();
            add(i % shape_.stocks);
        }
        wait_until(9, 30);
        event(itch::EventCode::start_of_market_hours);
        for (std::size_t stock = 0; stock < shape_.stocks; ++stock) {
            auction(stock, itch::CrossType::opening);
        }
    }

    void close_the_day() {
        wait_until(16, 0);
        event(itch::EventCode::end_of_market_hours);
        for (std::size_t stock = 0; stock < shape_.stocks; ++stock) {
            auction(stock, itch::CrossType::closing);
        }
        wait_until(20, 0);
        for (std::size_t stock = 0; stock < shape_.stocks; ++stock) {
            while (const auto place = any_order(stock)) {
                remove(stock, *place);
            }
        }
        event(itch::EventCode::end_of_system_hours);
        event(itch::EventCode::end_of_messages);
    }

    void change(std::size_t stock) {
        pass_time();
        const std::uint64_t what = below(100);
        const auto place = any_order(stock);
        if (!place || what < 45) {
            add(stock);
        } else if (what < 60) {
            remove(stock, *place);
        } else if (what < 68) {
            cancel(stock, *place);
        } else if (what < 80) {
            replace(stock, *place);
        } else if (what < 95) {
            arrive(stock);
        } else if (what < 98) {
            hidden_trade(stock);
        } else {
            write(itch::NetOrderImbalance{
                .time = time_, .paired_shares = below(10'000), .imbalance_shares = below(10'000),
                .far_price = {}, .near_price = {}, .current_reference_price = {500'000},
                .locate = locate(stock), .tracking = 0,
                .imbalance_direction = itch::ImbalanceDirection::none, .stock = symbol(stock),
                .cross_type = itch::ImbalanceCrossType::closing,
                .price_variation_indicator = itch::PriceVariation::less_than_1_percent});
        }
    }

    std::optional<Place> any_order(std::size_t stock) {
        const std::size_t first = below(2);
        for (const std::size_t side : {first, 1 - first}) {
            const Side& prices = stocks_[stock].sides[side];
            if (!prices.empty()) {
                const auto skip = static_cast<std::ptrdiff_t>(below(prices.size()));
                const auto price = std::next(prices.begin(), skip);
                return Place{side, price->first, below(price->second.size())};
            }
        }
        return std::nullopt;
    }
    Order& order_at(std::size_t stock, const Place& place) {
        return stocks_[stock].sides[place.side].at(place.key)[place.at];
    }
    void forget(std::size_t stock, const Place& place) {
        Side& prices = stocks_[stock].sides[place.side];
        std::vector<Order>& line = prices.at(place.key);
        line.erase(line.begin() + static_cast<std::ptrdiff_t>(place.at));
        if (line.empty()) {
            prices.erase(place.key);
        }
    }

    // Around $50, and on its own side of the best opposite price while the stock trades
    std::int64_t new_key(std::size_t stock, std::size_t side) {
        const std::int64_t price = 500'000 + cent * (static_cast<std::int64_t>(below(21)) - 10);
        const Side& opposite = stocks_[stock].sides[1 - side];
        if (!stocks_[stock].trading || opposite.empty()) {
            return price_of(side, price);
        }
        const std::int64_t best = price_of(1 - side, opposite.begin()->first);
        return side == 0 ? -std::min(price, best - cent) : std::max(price, best + cent);
    }
    std::uint32_t new_shares() { return static_cast<std::uint32_t>(1 + below(500)); }

    void add(std::size_t stock) {
        const std::size_t side = below(2);
        add(stock, side, new_key(stock, side));
    }
    void add(std::size_t stock, std::size_t side, std::int64_t key) {
        const Order order{.ref = ++last_ref_, .shares = new_shares()};
        stocks_[stock].sides[side][key].push_back(order);
        const itch::AddOrder message{.time = time_, .ref = order.ref,
                                     .price = {price_of(side, key)}, .shares = order.shares,
                                     .locate = locate(stock), .tracking = 2, .side = code(side),
                                     .stock = symbol(stock)};
        if (one_in(8)) {
            write(itch::AddOrderMpid{
                .time = message.time, .ref = message.ref, .price = message.price,
                .shares = message.shares, .locate = message.locate, .tracking = message.tracking,
                .side = message.side, .stock = message.stock,
                .attribution = {'M', 'M', 'K', 'R'}});
        } else {
            write(message);
        }
    }

    void remove(std::size_t stock, const Place& place) {
        write(itch::OrderDelete{.time = time_, .ref = order_at(stock, place).ref,
                                .locate = locate(stock), .tracking = 3});
        forget(stock, place);
    }

    void cancel(std::size_t stock, const Place& place) {
        Order& order = order_at(stock, place);
        if (order.shares == 1) {
            return remove(stock, place);
        }
        const auto shares = static_cast<std::uint32_t>(1 + below(order.shares - 1));
        order.shares -= shares;
        write(itch::OrderCancel{.time = time_, .ref = order.ref, .cancelled_shares = shares,
                                .locate = locate(stock), .tracking = 4});
    }

    void replace(std::size_t stock, const Place& place) {
        const std::uint64_t old_ref = order_at(stock, place).ref;
        forget(stock, place);
        const std::int64_t key = one_in(4) ? place.key : new_key(stock, place.side);
        const Order order{.ref = ++last_ref_, .shares = new_shares()};
        stocks_[stock].sides[place.side][key].push_back(order);
        write(itch::OrderReplace{.time = time_, .old_ref = old_ref, .new_ref = order.ref,
                                 .price = {price_of(place.side, key)}, .shares = order.shares,
                                 .locate = locate(stock), .tracking = 5});
    }

    void hidden_trade(std::size_t stock) {
        write(itch::Trade{.time = time_, .ref = 0, .price = {500'050}, .match = ++last_match_,
                          .shares = new_shares(), .locate = locate(stock), .tracking = 6,
                          .side = itch::Side::buy, .stock = symbol(stock)});
    }

    // One buyer or seller that takes from 1 to 6 orders. Only a trading stock has them
    void arrive(std::size_t stock) {
        const std::size_t side = below(2);
        const Side& prices = stocks_[stock].sides[side];
        if (!stocks_[stock].trading) {
            return;
        }
        // Two in the same nanosecond would read as one that names an order twice
        if (last_arrival_ == std::tuple(time_.value, stock, side)) {
            ++time_.value;
        }
        last_arrival_ = {time_.value, stock, side};
        for (std::uint64_t left = 1 + below(6); left > 0 && !prices.empty(); --left) {
            const auto& [key, line] = *prices.begin();
            // The day passes over the first in line now and then, and does not say why
            const Place place{side, key, line.size() > 1 && one_in(20) ? std::size_t{1} : 0};
            const std::uint32_t held = order_at(stock, place).shares;
            const std::uint32_t shares =
                left == 1 ? static_cast<std::uint32_t>(1 + below(held)) : held;
            if (one_in(6)) {
                execute_with_price(stock, place, shares, price_of(side, key) + 50,
                                   itch::Printable::yes, ++last_match_);
            } else {
                write(itch::OrderExecuted{.time = time_, .ref = order_at(stock, place).ref,
                                          .match = ++last_match_, .executed_shares = shares,
                                          .locate = locate(stock), .tracking = 6});
                take(stock, place, shares);
            }
            if (one_in(6)) {
                hidden_trade(stock);
            }
        }
    }
    void take(std::size_t stock, const Place& place, std::uint32_t shares) {
        Order& order = order_at(stock, place);
        order.shares -= shares;
        if (order.shares == 0) {
            forget(stock, place);
        }
    }
    void execute_with_price(std::size_t stock, const Place& place, std::uint32_t shares,
                            std::int64_t price, itch::Printable printable, std::uint64_t match) {
        write(itch::OrderExecutedWithPrice{
            .time = time_, .ref = order_at(stock, place).ref, .match = match,
            .execution_price = {price}, .executed_shares = shares, .locate = locate(stock),
            .tracking = 6, .printable = printable});
        take(stock, place, shares);
    }

    // Two orders that would trade at once if the stock were open
    void cross(std::size_t stock) {
        add(stock, 0, -(500'000 + 20 * cent));
        add(stock, 1, 500'000 - 20 * cent);
    }

    // Trades the first orders of both sides at one price until the book no longer crosses
    void auction(std::size_t stock, itch::CrossType type) {
        auto& [bids, asks] = stocks_[stock].sides;
        if (bids.empty() || asks.empty()) {
            return;
        }
        const std::uint64_t match = ++last_match_;
        const std::int64_t price = asks.begin()->first;
        std::uint64_t traded = 0;
        do {
            const Place bid{0, bids.begin()->first, 0};
            const Place ask{1, asks.begin()->first, 0};
            const std::uint32_t shares =
                std::min(order_at(stock, bid).shares, order_at(stock, ask).shares);
            execute_with_price(stock, bid, shares, price, itch::Printable::no, match);
            execute_with_price(stock, ask, shares, price, itch::Printable::no, match);
            traded += shares;
        } while (!bids.empty() && !asks.empty() && -bids.begin()->first >= asks.begin()->first);
        write(itch::CrossTrade{.time = time_, .shares = traded, .cross_price = {price},
                               .match = match, .locate = locate(stock), .tracking = 6,
                               .stock = symbol(stock), .cross_type = type});
    }

    std::uint64_t seed_;
    std::uint64_t draws_ = 0;
    DayShape shape_;
    std::vector<Stock> stocks_;
    std::vector<std::byte> file_;
    messages::DayNanos time_{};
    std::tuple<std::uint64_t, std::size_t, std::size_t> last_arrival_{};
    std::uint64_t last_ref_ = 0;
    std::uint64_t last_match_ = 0;
};

inline std::vector<std::byte> generated_day(std::uint64_t seed, const DayShape& shape) {
    return DayMaker(seed, shape).make();
}

}  // namespace darkstar::venue
