#pragma once

#include "darkstar/messages/Itch.h"

#include <cstddef>
#include <span>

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

}  // namespace darkstar::messages::itch
