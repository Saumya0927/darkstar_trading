#include "darkstar/messages/Text.h"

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

}  // namespace darkstar::messages::itch
