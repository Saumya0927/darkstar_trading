// Dispatch must handle an input exactly when its type and length match, and give back its bytes
#include "darkstar/messages/Itch.h"
#include "darkstar/messages/Text.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace {

using namespace darkstar::messages;
using namespace darkstar::messages::itch;

bool printable(char c) { return c >= ' ' && c <= '~'; }

// A handled message must encode back to exactly its bytes and render as one printable line
struct EncodesBack {
    std::span<const std::byte> input;
    std::optional<std::uint16_t> locate;
    template <class Message>
    void on(const Message& message) {
        std::array<std::byte, Message::bytes> out{};
        encode(message, out);
        std::array<char, longest_line> line{};
        const std::size_t length = render(message, line);
        const std::span<const char> text = std::span(line).first(length);
        if (!std::ranges::equal(out, input) || message.locate != locate || length == 0 ||
            !std::ranges::all_of(text, printable) ||
            render(message, std::span(line).first(length - 1)) != 0) {
            __builtin_trap();
        }
    }
};

// Each type's length by its type byte, 0 for a byte no type uses, built from the structs alone
template <class... Message>
consteval std::array<std::size_t, 256> lengths() {
    std::array<std::size_t, 256> out{};
    ((out[static_cast<unsigned char>(Message::type)] = Message::bytes), ...);
    return out;
}

constexpr auto length_of =
    lengths<SystemEvent, StockDirectory, StockTradingAction, RegShoRestriction,
            MarketParticipantPosition, MwcbDeclineLevel, MwcbStatus, IpoQuotingPeriodUpdate,
            LuldAuctionCollar, OperationalHalt, AddOrder, AddOrderMpid, OrderExecuted,
            OrderExecutedWithPrice, OrderCancel, OrderDelete, OrderReplace, Trade, CrossTrade,
            BrokenTrade, NetOrderImbalance, RetailPriceImprovement, DirectListingPriceDiscovery>();

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    const std::span<const std::byte> bytes(reinterpret_cast<const std::byte*>(data), size);
    const ItchView view(bytes);
    const auto type = view.type();
    const auto locate = view.locate();
    const bool view_agrees = type.has_value() == (size > 0) && locate.has_value() == (size >= 3) &&
                             (!type || static_cast<unsigned char>(*type) == data[0]) &&
                             (!locate || *locate == ((data[1] << 8) | data[2]));
    EncodesBack handler{bytes, locate};
    const Dispatch result = dispatch_itch(bytes, handler);
    const std::size_t wanted = size == 0 ? 0 : length_of[data[0]];
    const Dispatch expected = size == 0      ? Dispatch::bad_size
                              : wanted == 0  ? Dispatch::unknown_type
                              : size == wanted ? Dispatch::handled
                                               : Dispatch::bad_size;
    if (result != expected || !view_agrees) {
        __builtin_trap();
    }
    return 0;
}
