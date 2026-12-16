#pragma once

#include "darkstar/platform/Clock.h"
#include "darkstar/platform/Error.h"
#include "darkstar/platform/File.h"
#include "darkstar/platform/Step.h"
#include "darkstar/platform/UdpSocket.h"
#include "darkstar/sample/Config.h"
#include "darkstar/sample/Messages.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>

namespace darkstar::platform {
class Machine;
class Program;
class Runner;
} // namespace darkstar::platform

namespace darkstar::sample {

// Sends a ping message every 10 ms and records each answer's round trip in a file
class Ping {
public:
    Ping(platform::Clock& clock, platform::Program& program, platform::UdpSocket socket, platform::File file,
         std::uint64_t count);
    Ping(const Ping&) = delete;
    Ping& operator=(const Ping&) = delete;
    platform::StepResult step();

private:
    // The most the real receive_batch returns in one call
    static constexpr std::size_t batch = 32;
    static constexpr std::uint64_t window = 256;  // the most recent pings an answer is still accepted for
    static constexpr std::uint64_t flush_every = 100;

    struct Sent {
        platform::Ticks at = 0;
        bool awaiting = false;  // sent and not yet answered
    };

    bool take(const PingMessage& answer);
    bool record(const PingMessage& answer, platform::Ticks arrived);

    platform::Clock& clock_;
    platform::Program& program_;
    platform::UdpSocket socket_;
    platform::File file_;
    std::uint64_t count_;
    platform::Ticks interval_;
    platform::Ticks last_wait_;
    std::uint64_t sent_ = 0;
    platform::Ticks first_send_ = 0;
    platform::Ticks next_send_ = 0;
    platform::Ticks wait_until_ = 0;
    std::uint64_t unflushed_ = 0;
    bool flushing_ = false;
    std::array<Sent, window> sends_{};
    std::array<std::array<std::byte, ping_bytes>, batch> storage_{};
    std::array<platform::Datagram, batch> slots_{};
};

std::expected<void, platform::Error> assemble_ping(platform::Machine& machine, platform::Runner& runner,
                                                    const PingConfig& config);

} // namespace darkstar::sample
