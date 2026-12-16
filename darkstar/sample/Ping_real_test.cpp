#include "darkstar/sample/Ping.h"

#include "darkstar/platform/Machine.h"
#include "darkstar/platform/Runner.h"
#include "darkstar/sample/ExitCodes.h"
#include "darkstar/sample/Pong.h"
#include "darkstar/sample/SystemCallFaults.h"
#include "darkstar/testkit/Cores.h"
#include "darkstar/testkit/RunProgram.h"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace darkstar::sample {
namespace {

constexpr platform::Endpoint any_loopback_port{.address = 0x7F000001, .port = 0};

// Ping stepped by hand, with no runner thread, so the test decides when each step happens.
struct Rig {
    platform::Machine machine{platform::CorePlan{.off_path = {testkit::first_allowed_core()}}};
    platform::Runner runner{machine};
};

std::vector<PingMessage> pings_waiting(platform::UdpSocket& socket) {
    std::vector<PingMessage> pings;
    std::array<std::array<std::byte, 64>, 8> storage{};
    std::array<platform::Datagram, 8> slots{};
    for (int empty_polls = 0; empty_polls < 100;) {
        for (std::size_t i = 0; i < slots.size(); ++i) {
            slots[i].buffer = storage[i];
        }
        const auto received = socket.receive_batch(slots);
        if (!received || *received == 0) {
            ++empty_polls;
            continue;
        }
        for (std::size_t i = 0; i < *received; ++i) {
            if (const auto ping = decode_ping(slots[i].buffer.first(slots[i].size))) {
                pings.push_back(*ping);
            }
        }
    }
    return pings;
}

// A step 3.5 or more beats late sends one ping and asks to wake at the first beat of the schedule
// after it sent, not at the beats it missed, which would send a burst. The send happens somewhere
// between the clock readings either side of the step, so the test checks order, not an exact time:
// a test thread paused at the wrong moment only moves the send later.
TEST(Ping, SkipsTheBeatsItMissed) {
    Rig rig;
    auto socket = rig.machine.udp(any_loopback_port);
    auto peer = rig.machine.udp(any_loopback_port);
    ASSERT_TRUE(socket && peer);
    ASSERT_TRUE(socket->connect(peer->local()));
    auto file = rig.machine.open_file(testkit::scratch_path("skips.bin"), true);
    ASSERT_TRUE(file);
    platform::Clock& clock = rig.machine.clock();
    Ping ping(clock, rig.runner.program(), std::move(*socket), std::move(*file), 10);
    const platform::Ticks beat = clock.ticks_per_second() / 100;

    const platform::StepResult first = ping.step();
    ASSERT_EQ(first.kind, platform::StepResult::Kind::wake_at);
    while (clock.now() < first.wake + 2 * beat + beat / 2) {
    }
    const platform::Ticks before = clock.now();
    const platform::StepResult late = ping.step();
    const platform::Ticks after = clock.now();
    EXPECT_EQ(late.kind, platform::StepResult::Kind::wake_at);
    EXPECT_EQ((late.wake - first.wake) % beat, 0U) << "the wake is on the schedule's beats";
    EXPECT_GT(late.wake, before) << "no missed beat is sent";
    EXPECT_LE(late.wake, after + beat) << "the first beat after the send";

    const auto sent = pings_waiting(*peer);
    ASSERT_EQ(sent.size(), 2U);
    EXPECT_EQ(sent[0].sequence, 0U);
    EXPECT_EQ(sent[1].sequence, 1U);
}

struct PairConfig {
    std::uint64_t count;
    std::string path;
};

// Ping and a pong in one program, on loopback.
std::expected<void, platform::Error> assemble_pair(platform::Machine& machine, platform::Runner& runner,
                                                   const PairConfig& config) {
    auto pong_socket = machine.udp(any_loopback_port);
    if (!pong_socket) {
        return std::unexpected(pong_socket.error());
    }
    const platform::Endpoint pong_at = pong_socket->local();
    const platform::WakeId wake = pong_socket->wake_id();
    auto& pong = runner.emplace<Pong>(platform::Placement::off_path, testkit::first_allowed_core(), runner.program(),
                                      std::move(*pong_socket));
    runner.wake_on(pong, wake);
    return assemble_ping(machine, runner,
                         PingConfig{.local = any_loopback_port, .pong = pong_at, .count = config.count,
                                    .path = config.path, .core = testkit::first_allowed_core()});
}

// The first flush, after 100 records, fails: ping stops with exit code 4 within a few pings, not
// after all 300 and the final flush.
TEST(Ping, FailedFlushStopsPingAtOnce) {
    const PairConfig config{.count = 300, .path = testkit::scratch_path("failed_flush.bin")};
    faults::fdatasync_failures = 1;
    EXPECT_EQ(testkit::run_program(assemble_pair, config), file_failed);
    faults::fdatasync_failures = 0;
    platform::Machine machine{platform::CorePlan{.off_path = {testkit::first_allowed_core()}}};
    const auto file = machine.open_file(config.path, false);
    ASSERT_TRUE(file);
    EXPECT_GE(file->appended(), 100 * record_bytes);
    EXPECT_LE(file->appended(), 110 * record_bytes);
}

// The pong this ping sends to need not exist: each test fails ping's first send or receive.
PingConfig lone_ping(const std::string& path) {
    return PingConfig{.local = any_loopback_port, .pong = {.address = 0x7F000001, .port = 9},
                      .count = 5, .path = testkit::scratch_path(path), .core = testkit::first_allowed_core()};
}

TEST(Ping, FailedReceiveStopsPing) {
    faults::recvmmsg_failures = 1;
    EXPECT_EQ(testkit::run_program(assemble_ping, lone_ping("failed_receive.bin")), network_failed);
    faults::recvmmsg_failures = 0;
}

TEST(Ping, FailedSendStopsPing) {
    faults::send_failures = 1;
    EXPECT_EQ(testkit::run_program(assemble_ping, lone_ping("failed_send.bin")), network_failed);
    faults::send_failures = 0;
}

} // namespace
} // namespace darkstar::sample
