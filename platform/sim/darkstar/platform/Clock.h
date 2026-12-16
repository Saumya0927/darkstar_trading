#pragma once

#include "darkstar/platform/Step.h"

#include <cstdint>

namespace darkstar::platform {

namespace detail {
class WorldState;
}

class Clock {
public:
    [[nodiscard]] Ticks now() const noexcept;
    // Always nominal. The counter itself runs at the machine's drawn rate, which can differ.
    [[nodiscard]] std::uint64_t ticks_per_second() const noexcept;

private:
    friend class Machine;
    Clock(detail::WorldState& world, std::uint32_t machine) noexcept
        : world_(&world), machine_(machine) {}

    detail::WorldState* world_;
    std::uint32_t machine_;
};

}  // namespace darkstar::platform
