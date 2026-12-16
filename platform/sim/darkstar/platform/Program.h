#pragma once

#include <cstdint>

namespace darkstar::platform {

namespace detail {
class WorldState;
}

// Ends the simulated program it belongs to, never the run.
class Program {
public:
    Program(const Program&) = delete;
    Program& operator=(const Program&) = delete;

    void stop(int exit_code) noexcept;  // 0 to 255, and the first stop decides the exit code

private:
    friend class Runner;
    friend class World;
    friend class detail::WorldState;
    Program() = default;

    detail::WorldState* world_ = nullptr;
    std::uint32_t id_ = 0;
};

}  // namespace darkstar::platform
