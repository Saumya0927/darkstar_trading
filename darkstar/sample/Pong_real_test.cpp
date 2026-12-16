#include "darkstar/sample/Pong.h"

#include "darkstar/platform/Machine.h"
#include "darkstar/platform/Program.h"
#include "darkstar/platform/Runner.h"
#include "darkstar/sample/ExitCodes.h"
#include "darkstar/sample/SystemCallFaults.h"
#include "darkstar/testkit/Cores.h"
#include "darkstar/testkit/RunProgram.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

namespace darkstar::sample {
namespace {

constexpr platform::Endpoint any_loopback_port{.address = 0x7F000001, .port = 0};

// Pong stepped by hand, with no runner thread, so one step sees every datagram sent before it.
struct Rig {
    platform::Machine machine{platform::CorePlan{.off_path = {testkit::first_allowed_core()}}};
    platform::Runner runner{machine};
};

struct Answer {
    platform::Endpoint from;
    std::vector<std::byte> bytes;
    bool operator==(const Answer&) const = default;
};

std::vector<std::byte> filler(std::size_t size) { return std::vector<std::byte>(size, std::byte{0xAB}); }

Answer from(platform::Endpoint pong, std::span<const std::byte> bytes) {
    return Answer{.from = pong, .bytes = {bytes.begin(), bytes.end()}};
}

// Everything waiting on the socket; a run of empty polls means nothing more is on its way.
std::vector<Answer> drain(platform::UdpSocket& socket) {
    std::vector<Answer> answers;
    std::array<std::array<std::byte, 2048>, 8> storage{};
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
            answers.push_back(from(slots[i].source, slots[i].buffer.first(slots[i].size)));
        }
    }
    return answers;
}

TEST(Pong, SleepsUntilAPingArrives) {
    Rig rig;
    auto socket = rig.machine.udp(any_loopback_port);
    ASSERT_TRUE(socket);
    Pong pong(rig.runner.program(), std::move(*socket));
    const platform::StepResult result = pong.step();
    EXPECT_EQ(result.kind, platform::StepResult::Kind::wake_at);
    EXPECT_EQ(result.wake, std::numeric_limits<platform::Ticks>::max());
}

// The real receive drops a datagram the kernel cut short and moves the later slots, buffers and
// all, into its place: the answers must still be the right bytes, each to its own sender.
TEST(Pong, AnswersOnlyPingsEachToItsSender) {
    Rig rig;
    auto pong_socket = rig.machine.udp(any_loopback_port);
    auto a = rig.machine.udp(any_loopback_port);
    auto b = rig.machine.udp(any_loopback_port);
    ASSERT_TRUE(pong_socket && a && b);
    const platform::Endpoint pong_at = pong_socket->local();
    Pong pong(rig.runner.program(), std::move(*pong_socket));

    const auto a0 = encode_ping(PingMessage{.sequence = 0, .sent = 0xF0F1F2F3F4F5F6F7});
    const auto b0 = encode_ping(PingMessage{.sequence = 0, .sent = 0x8081828384858687});
    const auto a1 = encode_ping(PingMessage{.sequence = 1, .sent = 0xE0E1E2E3E4E5E6E7});
    const auto b1 = encode_ping(PingMessage{.sequence = 1, .sent = 0x9091929394959697});
    ASSERT_TRUE(a->send(pong_at, a0));
    ASSERT_TRUE(b->send(pong_at, filler(0)));
    ASSERT_TRUE(a->send(pong_at, filler(17)));
    ASSERT_TRUE(b->send(pong_at, b0));
    ASSERT_TRUE(a->send(pong_at, filler(5)));
    ASSERT_TRUE(b->send(pong_at, filler(300)));
    ASSERT_TRUE(a->send(pong_at, a1));
    ASSERT_TRUE(b->send(pong_at, filler(15)));
    ASSERT_TRUE(b->send(pong_at, b1));

    EXPECT_EQ(pong.step().kind, platform::StepResult::Kind::wake_at);
    EXPECT_EQ(drain(*a), (std::vector<Answer>{from(pong_at, a0), from(pong_at, a1)}));
    EXPECT_EQ(drain(*b), (std::vector<Answer>{from(pong_at, b0), from(pong_at, b1)}));
}

TEST(Pong, AFullBatchAsksForAnotherStep) {
    Rig rig;
    auto pong_socket = rig.machine.udp(any_loopback_port);
    auto a = rig.machine.udp(any_loopback_port);
    ASSERT_TRUE(pong_socket && a);
    const platform::Endpoint pong_at = pong_socket->local();
    Pong pong(rig.runner.program(), std::move(*pong_socket));

    std::vector<Answer> expected;
    for (std::uint64_t i = 0; i < 40; ++i) {
        const auto ping = encode_ping(PingMessage{.sequence = i, .sent = 1000 + i});
        ASSERT_TRUE(a->send(pong_at, ping));
        expected.push_back(from(pong_at, ping));
    }
    EXPECT_EQ(pong.step().kind, platform::StepResult::Kind::worked);
    EXPECT_EQ(pong.step().kind, platform::StepResult::Kind::wake_at);
    EXPECT_EQ(drain(*a), expected);
}

TEST(Pong, FailedReceiveStopsPong) {
    faults::recvmmsg_failures = 1;
    const PongConfig config{.local = any_loopback_port, .core = testkit::first_allowed_core()};
    EXPECT_EQ(testkit::run_program(assemble_pong, config), network_failed);
    faults::recvmmsg_failures = 0;
}

// A failed answer belongs to its sender alone: pong drops it and answers the next ping.
TEST(Pong, FailedSendLeavesPongAnswering) {
    Rig rig;
    auto pong_socket = rig.machine.udp(any_loopback_port);
    auto a = rig.machine.udp(any_loopback_port);
    ASSERT_TRUE(pong_socket && a);
    const platform::Endpoint pong_at = pong_socket->local();
    Pong pong(rig.runner.program(), std::move(*pong_socket));

    const auto a0 = encode_ping(PingMessage{.sequence = 0, .sent = 1000});
    const auto a1 = encode_ping(PingMessage{.sequence = 1, .sent = 1001});
    ASSERT_TRUE(a->send(pong_at, a0));
    ASSERT_TRUE(a->send(pong_at, a1));
    faults::sendto_failures = 1;
    (void)pong.step();
    faults::sendto_failures = 0;
    EXPECT_EQ(drain(*a), (std::vector<Answer>{from(pong_at, a1)}));
    EXPECT_FALSE(platform::stopped_for_main(rig.runner.program()));
}

} // namespace
} // namespace darkstar::sample
