#pragma once

#include <concepts>
#include <cstdint>

namespace darkstar::platform {

using Ticks = std::uint64_t;  // timestamp counter units

struct StepResult {
    enum class Kind : std::uint8_t { worked, idle, wake_at };
    Kind kind;
    Ticks wake;  // used only by wake_at
};

enum class Placement : std::uint8_t { hot, off_path };

template <class C>
concept Component = requires(C& c) {
    { c.step() } -> std::same_as<StepResult>;
};

}  // namespace darkstar::platform
