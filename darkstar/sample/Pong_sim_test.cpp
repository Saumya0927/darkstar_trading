#include "darkstar/sample/Pong.h"

#include "darkstar/platform/Machine.h"
#include "darkstar/platform/Runner.h"
#include "darkstar/testkit/Cores.h"
#include "darkstar/testkit/RunProgram.h"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <limits>
#include <utility>

namespace darkstar::sample {
namespace {

constexpr std::uint16_t pong_port = 9001;
constexpr std::uint64_t pings = 10;

struct ProbeConfig {
    std::uint64_t slowest_us;  // a longer round trip ends the run with exit code 13
};

// Sends one ping at a time and checks it comes back unchanged, from pong, and soon enough.
struct Prober {
    platform::Clock& clock;
    platform::Program& program;
    platform::UdpSocket socket;
    platform::Endpoint pong;
    platform::Ticks slowest;
    std::uint64_t answered = 0;
    bool waiting = false;
    platform::Ticks sent_at = 0;

    [[nodiscard]] PingMessage next() const {
        return PingMessage{.sequence = answered, .sent = 1000 + answered};
    }

    platform::StepResult step() {
        if (!waiting) {
            sent_at = clock.now();
            if (!socket.send(pong, encode_ping(next()))) {
                program.stop(10);
            }
            waiting = true;
            return {.kind = platform::StepResult::Kind::idle, .wake = 0};
        }
        std::array<std::byte, 64> storage{};
        std::array<platform::Datagram, 1> slots{};
        slots[0].buffer = storage;
        const auto received = socket.receive_batch(slots);
        if (!received) {
            program.stop(11);
        } else if (*received == 1) {
            const platform::Datagram& echo = slots[0];
            if (echo.source != pong || decode_ping(echo.buffer.first(echo.size)) != next()) {
                program.stop(12);
            } else if (clock.now() - sent_at > slowest) {
                program.stop(13);
            } else if (++answered == pings) {
                program.stop(0);
            }
            waiting = false;
            return {.kind = platform::StepResult::Kind::worked, .wake = 0};
        }
        return {.kind = platform::StepResult::Kind::idle, .wake = 0};
    }
};

std::expected<void, platform::Error> assemble_probe(platform::Machine& machine, platform::Runner& runner,
                                                    const ProbeConfig& config) {
    const platform::Endpoint pong{.address = testkit::local_address(machine), .port = pong_port};
    if (auto assembled = assemble_pong(machine, runner, PongConfig{.local = pong, .core = testkit::first_allowed_core()});
        !assembled) {
        return assembled;
    }
    auto socket = machine.udp(platform::Endpoint{.address = pong.address, .port = 0});
    if (!socket) {
        return std::unexpected(socket.error());
    }
    const platform::Ticks slowest =
        config.slowest_us == std::numeric_limits<std::uint64_t>::max()
            ? std::numeric_limits<platform::Ticks>::max()
            : config.slowest_us * (machine.clock().ticks_per_second() / 1'000'000);
    const platform::WakeId wake = socket->wake_id();
    auto& prober = runner.emplace<Prober>(platform::Placement::off_path, testkit::first_allowed_core(),
                                          machine.clock(), runner.program(), std::move(*socket), pong, slowest);
    runner.wake_on(prober, wake);
    return {};
}

TEST(Pong, SendsEachPingBackUnchanged) {
    const ProbeConfig any_time{.slowest_us = std::numeric_limits<std::uint64_t>::max()};
    EXPECT_EQ(testkit::run_program(assemble_probe, any_time, {.perfect_network = true}), 0);
}

// Links take 5 us each way; a pong that waited for a poll instead of its socket would take about 1 ms.
TEST(Pong, WakesWhenAPingArrives) {
    EXPECT_EQ(testkit::run_program(assemble_probe, ProbeConfig{.slowest_us = 300}, {.perfect_network = true}), 0);
}

TEST(Pong, AssembleReportsAFailedBind) {
    // 10.0.0.99: the simulated machine is 10.0.0.1, so binding there fails.
    const PongConfig elsewhere{.local = {.address = 0x0A000063, .port = pong_port},
                               .core = testkit::first_allowed_core()};
    EXPECT_EQ(testkit::run_program(assemble_pong, elsewhere), 101);
}

} // namespace
} // namespace darkstar::sample
