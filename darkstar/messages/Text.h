#pragma once

#include "darkstar/messages/Itch.h"
#include "darkstar/messages/MoldUdp64.h"
#include "darkstar/messages/Ouch.h"
#include "darkstar/messages/SoupBinTcp.h"

#include <cstddef>
#include <span>

namespace darkstar::messages {

// Room for any line, with every byte escaped and every number at its widest
inline constexpr std::size_t longest_line = 512;

}  // namespace darkstar::messages

// Each render sits in its struct's namespace so generic code finds it by argument lookup
namespace darkstar::messages::itch {

// The type then name=value per field in the specification's order, or 0 when out is too small
[[nodiscard]] std::size_t render(const AddOrder& value, std::span<char> out) noexcept;
[[nodiscard]] std::size_t render(const AddOrderMpid& value, std::span<char> out) noexcept;
[[nodiscard]] std::size_t render(const OrderExecuted& value, std::span<char> out) noexcept;
[[nodiscard]] std::size_t render(const OrderExecutedWithPrice& value, std::span<char> out) noexcept;
[[nodiscard]] std::size_t render(const OrderCancel& value, std::span<char> out) noexcept;
[[nodiscard]] std::size_t render(const OrderDelete& value, std::span<char> out) noexcept;
[[nodiscard]] std::size_t render(const OrderReplace& value, std::span<char> out) noexcept;
[[nodiscard]] std::size_t render(const Trade& value, std::span<char> out) noexcept;
[[nodiscard]] std::size_t render(const CrossTrade& value, std::span<char> out) noexcept;
[[nodiscard]] std::size_t render(const BrokenTrade& value, std::span<char> out) noexcept;

[[nodiscard]] std::size_t render(const SystemEvent& value, std::span<char> out) noexcept;
[[nodiscard]] std::size_t render(const StockDirectory& value, std::span<char> out) noexcept;
[[nodiscard]] std::size_t render(const StockTradingAction& value, std::span<char> out) noexcept;
[[nodiscard]] std::size_t render(const RegShoRestriction& value, std::span<char> out) noexcept;
[[nodiscard]] std::size_t render(const MarketParticipantPosition& value,
                                 std::span<char> out) noexcept;
[[nodiscard]] std::size_t render(const MwcbDeclineLevel& value, std::span<char> out) noexcept;
[[nodiscard]] std::size_t render(const MwcbStatus& value, std::span<char> out) noexcept;
[[nodiscard]] std::size_t render(const IpoQuotingPeriodUpdate& value, std::span<char> out) noexcept;
[[nodiscard]] std::size_t render(const LuldAuctionCollar& value, std::span<char> out) noexcept;
[[nodiscard]] std::size_t render(const OperationalHalt& value, std::span<char> out) noexcept;
[[nodiscard]] std::size_t render(const NetOrderImbalance& value, std::span<char> out) noexcept;
[[nodiscard]] std::size_t render(const RetailPriceImprovement& value, std::span<char> out) noexcept;
[[nodiscard]] std::size_t render(const DirectListingPriceDiscovery& value,
                                 std::span<char> out) noexcept;

}  // namespace darkstar::messages::itch

namespace darkstar::messages::mold {

[[nodiscard]] std::size_t render(const DownstreamHeader& value, std::span<char> out) noexcept;
[[nodiscard]] std::size_t render(const RequestPacket& value, std::span<char> out) noexcept;

}  // namespace darkstar::messages::mold

namespace darkstar::messages::soup {

// Shows a payload by its size, since what is inside belongs to another protocol
[[nodiscard]] std::size_t render(const SoupPacket& value, std::span<char> out) noexcept;
// Leaves the password out of the line, which may end up in a log
[[nodiscard]] std::size_t render(const LoginRequest& value, std::span<char> out) noexcept;
[[nodiscard]] std::size_t render(const LoginAccepted& value, std::span<char> out) noexcept;
[[nodiscard]] std::size_t render(const LoginRejected& value, std::span<char> out) noexcept;

}  // namespace darkstar::messages::soup

namespace darkstar::messages::ouch {

[[nodiscard]] std::size_t render(const EnterOrder& value, std::span<char> out) noexcept;
[[nodiscard]] std::size_t render(const ReplaceOrderRequest& value, std::span<char> out) noexcept;
[[nodiscard]] std::size_t render(const CancelOrderRequest& value, std::span<char> out) noexcept;
[[nodiscard]] std::size_t render(const AccountQueryRequest& value, std::span<char> out) noexcept;
[[nodiscard]] std::size_t render(const SystemEvent& value, std::span<char> out) noexcept;
[[nodiscard]] std::size_t render(const OrderAccepted& value, std::span<char> out) noexcept;
[[nodiscard]] std::size_t render(const OrderReplaced& value, std::span<char> out) noexcept;
[[nodiscard]] std::size_t render(const OrderCanceled& value, std::span<char> out) noexcept;
[[nodiscard]] std::size_t render(const OrderExecuted& value, std::span<char> out) noexcept;
[[nodiscard]] std::size_t render(const Rejected& value, std::span<char> out) noexcept;
[[nodiscard]] std::size_t render(const CancelReject& value, std::span<char> out) noexcept;
[[nodiscard]] std::size_t render(const AccountQueryResponse& value, std::span<char> out) noexcept;

}  // namespace darkstar::messages::ouch
