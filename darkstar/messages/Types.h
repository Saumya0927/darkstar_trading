#pragma once

#include <array>
#include <compare>
#include <cstdint>

namespace darkstar::messages {

// One ten thousandth of a dollar so $67.67 is 676,700
struct Price {
    std::int64_t value = 0;
    auto operator<=>(const Price&) const = default;
};

// One hundred millionth of a dollar, used only by ITCH's circuit breaker levels
struct Price8 {
    std::int64_t value = 0;
    auto operator<=>(const Price8&) const = default;
};

// Nanoseconds since midnight in New York, not a clock reading
struct DayNanos {
    std::uint64_t value = 0;
    auto operator<=>(const DayNanos&) const = default;
};

using Symbol = std::array<char, 8>;
using Mpid = std::array<char, 4>;
using ClOrdId = std::array<char, 14>;
using SessionName = std::array<char, 10>;

enum class YesNo : char { yes = 'Y', no = 'N' };

[[nodiscard]] constexpr bool is_defined(YesNo value) noexcept {
    switch (value) {
    case YesNo::yes:
    case YesNo::no:
        return true;
    }
    return false;
}

}  // namespace darkstar::messages
