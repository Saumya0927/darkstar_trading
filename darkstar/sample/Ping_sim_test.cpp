#include "darkstar/sample/Ping.h"

#include "darkstar/platform/Machine.h"
#include "darkstar/platform/Runner.h"
#include "darkstar/platform/SeamObserver.h"
#include "darkstar/platform/World.h"
#include "darkstar/sample/Pong.h"
#include "darkstar/testkit/RunProgram.h"
#include "darkstar/testkit/RunWorld.h"
#include "darkstar/testkit/Seed.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <expected>
#include <span>
#include <utility>
#include <vector>

namespace darkstar::sample {
namespace {

constexpr std::int64_t us = 1'000;
constexpr std::int64_t second = 1'000'000'000;
constexpr platform::LinkSettings steady{.delay_ns = 50 * us, .jitter_ns = 0, .loss_ppm = 0, .duplicate_ppm = 0};
constexpr platform::LinkSettings lossy{.delay_ns = 50 * us, .jitter_ns = 0, .loss_ppm = 1'000'000, .duplicate_ppm = 0};

struct Pair {
    int ping_exit = -1;
    std::vector<Record> records;
    platform::Ticks ticks_per_second = 0;
    bool passed = false;
};

using PongAssemble = std::expected<void, platform::Error> (*)(platform::Machine&, platform::Runner&,
                                                              const PongConfig&);

// Ping on m1 and a pong on m2, then the records ping left on m1's disk.
Pair run_pair(std::uint64_t pings, platform::LinkSettings answers, PongAssemble pong = assemble_pong,
              platform::SeamObserver* observer = nullptr, std::uint64_t disk_bytes = 0) {
    platform::WorldConfig config{testkit::seed(), 10 * second, observer, nullptr};
    config.disk_bytes = disk_bytes;
    platform::World world(config);
    platform::Machine& m1 = world.add_machine("m1");
    platform::Machine& m2 = world.add_machine("m2");
    world.set_link(m1, m2, steady);
    world.set_link(m2, m1, answers);
    const platform::Endpoint pong_at{.address = world.address(m2), .port = 9001};
    world.start(m2, "pong", pong, PongConfig{.local = pong_at, .core = 1});
    world.start(m1, "ping", assemble_ping,
                PingConfig{.local = {.address = world.address(m1), .port = 9000}, .pong = pong_at,
                           .count = pings, .path = "pings.bin", .core = 1});
    const platform::RunResult result = testkit::run_world(world);
    Pair pair;
    pair.passed = result.passed;
    pair.ticks_per_second = m1.clock().ticks_per_second();
    for (const auto& exit : result.exits) {
        if (exit.program == "ping") {
            pair.ping_exit = exit.code;
        }
    }
    const auto bytes = world.file(m1, "pings.bin");
    for (std::size_t at = 0; at + record_bytes <= bytes.size(); at += record_bytes) {
        if (const auto record = decode_record(std::span(bytes).subspan(at, record_bytes))) {
            pair.records.push_back(*record);
        }
    }
    EXPECT_EQ(bytes.size() % record_bytes, 0U);
    return pair;
}

TEST(Ping, NumbersPingsFromZeroUpByOne) {
    const Pair pair = run_pair(20, steady);
    EXPECT_TRUE(pair.passed);
    EXPECT_EQ(pair.ping_exit, 0);
    ASSERT_EQ(pair.records.size(), 20U);
    for (std::uint64_t i = 0; i < pair.records.size(); ++i) {
        EXPECT_EQ(pair.records[i].sequence, i);
    }
}

// Links take 50 us each way, so no answer comes back sooner than 100 us, and one that waited for
// ping's next send would take about 10 ms; pings keep a 10 ms beat. Ticks are converted at the
// nominal rate, and a seed may run m1's counter as slow as 1/1.378 of it, so the floor is 50 us.
TEST(Ping, RecordHoldsSendAndArrival) {
    const Pair pair = run_pair(20, steady);
    ASSERT_EQ(pair.records.size(), 20U);
    const platform::Ticks shortest = pair.ticks_per_second / 20'000;
    const platform::Ticks beat = pair.ticks_per_second / 100;
    std::vector<platform::Ticks> round_trips;
    for (const Record& r : pair.records) {
        EXPECT_GE(r.arrived - r.sent, shortest) << r.sequence;
        EXPECT_GE(r.sent - pair.records[0].sent, r.sequence * beat) << r.sequence;
        round_trips.push_back(r.arrived - r.sent);
    }
    std::ranges::sort(round_trips);
    EXPECT_LT(round_trips[round_trips.size() / 2], pair.ticks_per_second / 1'000);
}

// Each ping leaves on a beat of its own schedule, within 100 us of it in most cases, not whenever a
// poll happens to run.
TEST(Ping, SendsOnTheBeat) {
    const Pair pair = run_pair(50, steady);
    ASSERT_EQ(pair.records.size(), 50U);
    const platform::Ticks beat = pair.ticks_per_second / 100;
    std::vector<platform::Ticks> past_beat;
    past_beat.reserve(pair.records.size());
    for (const Record& r : pair.records) {
        past_beat.push_back((r.sent - pair.records[0].sent) % beat);
    }
    std::ranges::sort(past_beat);
    EXPECT_LT(past_beat[past_beat.size() / 2], pair.ticks_per_second / 10'000);
}

// Answers 1.5 s late are still within the last 256 pings (2.56 s at the beat, 1.86 s on the fastest
// counter a seed draws), so they are recorded.
TEST(Ping, AcceptsAnAnswerSecondsLate) {
    const Pair pair = run_pair(300, platform::LinkSettings{.delay_ns = 1'500'000 * us, .jitter_ns = 0,
                                                           .loss_ppm = 0, .duplicate_ppm = 0});
    EXPECT_EQ(pair.ping_exit, 0);
    ASSERT_GE(pair.records.size(), 50U);
    for (std::uint64_t i = 0; i < pair.records.size(); ++i) {
        EXPECT_EQ(pair.records[i].sequence, i);
    }
}

TEST(Ping, PingWithoutAnAnswerGetsNoRecord) {
    const Pair pair = run_pair(20, lossy);
    EXPECT_EQ(pair.ping_exit, 0);
    EXPECT_TRUE(pair.records.empty());
}

// Answers take 155 ms, so the last few arrive after ping's final 100 ms wait: ping records none of
// those and still stops, with every record from before.
TEST(Ping, AnswerAfterTheLastWaitIsNotRecorded) {
    const Pair pair = run_pair(20, platform::LinkSettings{.delay_ns = 155'000 * us, .jitter_ns = 0,
                                                          .loss_ppm = 0, .duplicate_ppm = 0});
    EXPECT_EQ(pair.ping_exit, 0);
    ASSERT_FALSE(pair.records.empty());
    EXPECT_LT(pair.records.size(), 20U);
    for (std::uint64_t i = 0; i < pair.records.size(); ++i) {
        EXPECT_EQ(pair.records[i].sequence, i);
    }
}

// A flush takes at least 1.8 ms and answers come 10 ms apart, so some delay in this 1 ms sweep lands
// an answer while the final flush runs; recording it would leave bytes no flush covers, and ping
// would never stop.
TEST(Ping, StopsWhenAnAnswerArrivesDuringTheFinalFlush) {
    for (std::int64_t delay_ms = 100; delay_ms <= 140; ++delay_ms) {
        const Pair pair = run_pair(20, platform::LinkSettings{.delay_ns = delay_ms * 1'000 * us, .jitter_ns = 0,
                                                              .loss_ppm = 0, .duplicate_ppm = 0});
        EXPECT_EQ(pair.ping_exit, 0) << delay_ms << " ms";
    }
}

// Answers take 60 ms, less than ping's final 100 ms wait, so even the last ping's answer is recorded.
TEST(Ping, WaitsForAnswersAfterTheLastPing) {
    const Pair pair = run_pair(20, platform::LinkSettings{.delay_ns = 60'000 * us, .jitter_ns = 0, .loss_ppm = 0,
                                                          .duplicate_ppm = 0});
    EXPECT_EQ(pair.ping_exit, 0);
    EXPECT_EQ(pair.records.size(), 20U);
}

// A 100 byte disk holds four records: the fifth append fails, and ping stops with exit code 4.
TEST(Ping, FailedAppendStopsPing) {
    const Pair pair = run_pair(20, steady, assemble_pong, nullptr, 100);
    EXPECT_EQ(pair.ping_exit, 4);
}

// A socket with no peer fails its first send, so ping stops with exit code 3.
std::expected<void, platform::Error> assemble_unconnected_ping(platform::Machine& machine, platform::Runner& runner,
                                                               const PingConfig& config) {
    auto socket = machine.udp(config.local);
    auto file = machine.open_file(config.path, true);
    if (!socket || !file) {
        return std::unexpected(socket ? file.error() : socket.error());
    }
    runner.emplace<Ping>(platform::Placement::off_path, config.core, machine.clock(), runner.program(),
                         std::move(*socket), std::move(*file), config.count);
    return {};
}

TEST(Ping, FailedSendStopsPing) {
    const PingConfig config{.local = {.address = 0x0A000001, .port = 9000}, .pong = {.address = 0x0A000001, .port = 9001},
                            .count = 10, .path = "pings.bin", .core = 1};
    EXPECT_EQ(testkit::run_program(assemble_unconnected_ping, config), 3);
}

std::vector<PingMessage> heard;  // what the noisy pong received, in order

// Answers each ping with a copy of it twice, plus answers ping never sent and a short datagram.
struct NoisyPong {
    platform::Program& program;
    platform::UdpSocket socket;
    std::array<std::byte, 64> storage{};

    platform::StepResult step() {
        std::array<platform::Datagram, 1> slots{};
        slots[0].buffer = storage;
        const auto received = socket.receive_batch(slots);
        if (!received || *received == 0) {
            return {.kind = platform::StepResult::Kind::idle, .wake = 0};
        }
        const platform::Datagram& d = slots[0];
        const auto ping = decode_ping(d.buffer.first(d.size));
        if (!ping) {
            program.stop(20);
            return {.kind = platform::StepResult::Kind::idle, .wake = 0};
        }
        heard.push_back(*ping);
        const PingMessage future{.sequence = ping->sequence + 1, .sent = ping->sent};
        const PingMessage forged{.sequence = ping->sequence, .sent = ping->sent + 1};
        const std::array<std::byte, 5> short_one{};
        (void)socket.send(d.source, encode_ping(future));
        (void)socket.send(d.source, encode_ping(forged));
        (void)socket.send(d.source, short_one);
        (void)socket.send(d.source, encode_ping(*ping));
        (void)socket.send(d.source, encode_ping(*ping));
        return {.kind = platform::StepResult::Kind::worked, .wake = 0};
    }
};

std::expected<void, platform::Error> assemble_noisy_pong(platform::Machine& machine, platform::Runner& runner,
                                                         const PongConfig& config) {
    auto socket = machine.udp(config.local);
    if (!socket) {
        return std::unexpected(socket.error());
    }
    const platform::WakeId wake = socket->wake_id();
    auto& pong = runner.emplace<NoisyPong>(platform::Placement::off_path, config.core, runner.program(),
                                           std::move(*socket));
    runner.wake_on(pong, wake);
    return {};
}

TEST(Ping, RecordsEachPingOnceFromItsOwnAnswer) {
    heard.clear();
    const Pair pair = run_pair(20, steady, assemble_noisy_pong);
    EXPECT_EQ(pair.ping_exit, 0);
    ASSERT_EQ(heard.size(), 20U);
    ASSERT_EQ(pair.records.size(), 20U);
    for (std::uint64_t i = 0; i < pair.records.size(); ++i) {
        EXPECT_EQ(pair.records[i].sequence, i);
        EXPECT_EQ(pair.records[i].sent, heard[i].sent);
    }
}

// Machine m1's seam events in the order they happened.
struct Events final : platform::SeamObserver {
    std::vector<platform::EventKind> seen;
    void on_event(const platform::SeamEvent& e) override {
        if (e.machine == 0) {
            seen.push_back(e.kind);
        }
    }
    [[nodiscard]] std::vector<std::size_t> positions(platform::EventKind kind) const {
        std::vector<std::size_t> out;
        for (std::size_t i = 0; i < seen.size(); ++i) {
            if (seen[i] == kind) {
                out.push_back(i);
            }
        }
        return out;
    }
};

// A flush starts after every 100 records and once more at the end, and ping stops only after
// the last flush is done.
TEST(Ping, FlushesEveryHundredRecordsAndBeforeStopping) {
    Events events;
    const Pair pair = run_pair(250, steady, assemble_pong, &events);
    EXPECT_EQ(pair.ping_exit, 0);
    EXPECT_EQ(pair.records.size(), 250U);
    const auto appends = events.positions(platform::EventKind::append);
    const auto starts = events.positions(platform::EventKind::flush_start);
    const auto done = events.positions(platform::EventKind::flush_done);
    const auto stops = events.positions(platform::EventKind::program_stop);
    ASSERT_EQ(appends.size(), 250U);
    ASSERT_EQ(starts.size(), 3U);
    ASSERT_FALSE(done.empty());
    ASSERT_EQ(stops.size(), 1U);
    EXPECT_GT(starts[0], appends[99]);
    EXPECT_LT(starts[0], appends[100]);
    EXPECT_GT(starts[1], appends[199]);
    EXPECT_LT(starts[1], appends[200]);
    EXPECT_GT(starts[2], appends.back());
    EXPECT_GE(done.back(), starts[2]);
    EXPECT_GE(stops[0], done.back());
}

TEST(Ping, AssembleReportsAFailedBind) {
    // 10.0.0.99: the simulated machine is 10.0.0.1, so binding there fails.
    const PingConfig elsewhere{.local = {.address = 0x0A000063, .port = 9000},
                               .pong = {.address = 0x0A000001, .port = 9001},
                               .count = 10, .path = "pings.bin", .core = 1};
    EXPECT_EQ(testkit::run_program(assemble_ping, elsewhere), 101);
}

} // namespace
} // namespace darkstar::sample
