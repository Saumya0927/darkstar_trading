#pragma once

#include "darkstar/platform/Clock.h"
#include "darkstar/platform/Endpoint.h"
#include "darkstar/platform/Error.h"
#include "darkstar/platform/File.h"
#include "darkstar/platform/InputFile.h"
#include "darkstar/platform/Memory.h"
#include "darkstar/platform/UdpSocket.h"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <string_view>

namespace darkstar::platform {

// One simulated machine, made by World::add_machine.
class Machine {
public:
    Machine(const Machine&) = delete;
    Machine& operator=(const Machine&) = delete;

    Clock& clock() noexcept { return clock_; }
    [[nodiscard]] std::expected<UdpSocket, Error> udp(Endpoint local);  // port 0: a free port
    [[nodiscard]] std::expected<File, Error> open_file(std::string_view path, bool truncate);
    [[nodiscard]] std::expected<InputFile, Error> open_input(std::string_view path) const;
    [[nodiscard]] Memory memory(std::size_t bytes) const;
    [[nodiscard]] std::expected<std::uint64_t, Error> free_disk_bytes(std::string_view path) const;

private:
    friend class World;
    friend class Runner;
    friend class detail::WorldState;
    Machine(detail::WorldState& world, std::uint32_t index) noexcept
        : world_(&world), index_(index), clock_(world, index) {}

    detail::WorldState* world_;
    std::uint32_t index_;
    Clock clock_;
};

}  // namespace darkstar::platform
