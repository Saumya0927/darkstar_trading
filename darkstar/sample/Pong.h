#pragma once

#include "darkstar/platform/Error.h"
#include "darkstar/platform/Step.h"
#include "darkstar/platform/UdpSocket.h"
#include "darkstar/sample/Config.h"
#include "darkstar/sample/Messages.h"

#include <array>
#include <cstddef>
#include <expected>

namespace darkstar::platform {
class Machine;
class Program;
class Runner;
} // namespace darkstar::platform

namespace darkstar::sample {

class Pong {
public:
    Pong(platform::Program& program, platform::UdpSocket socket);
    Pong(const Pong&) = delete;
    Pong& operator=(const Pong&) = delete;
    platform::StepResult step();

private:
    // The most the real receive_batch returns in one call
    static constexpr std::size_t batch = 32;

    platform::Program& program_;
    platform::UdpSocket socket_;
    std::array<std::array<std::byte, ping_bytes>, batch> storage_{};
    std::array<platform::Datagram, batch> slots_{};
};

std::expected<void, platform::Error> assemble_pong(platform::Machine& machine, platform::Runner& runner,
                                                   const PongConfig& config);

} // namespace darkstar::sample
