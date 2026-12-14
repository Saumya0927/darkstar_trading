#include "darkstar/platform/Machine.h"
#include "darkstar/platform/Runner.h"
#include "darkstar/platform/SeamObserver.h"
#include "darkstar/platform/World.h"
#include "darkstar/platform/internal/Clocks.h"
#include "darkstar/testkit/RunWorld.h"
#include "darkstar/testkit/Seed.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace darkstar::platform {
namespace {

constexpr std::int64_t us = 1'000;
constexpr std::int64_t ms = 1'000'000;
constexpr std::int64_t second = 1'000 * ms;

struct Seen {
    std::int64_t time;
    std::uint16_t machine, program, component;
    EventKind kind;
    std::uint32_t channel;
    std::size_t size;
};

struct Recorder final : SeamObserver {
    std::vector<Seen> events;
    void on_event(const SeamEvent& e) override {
        events.push_back({e.time_ns, e.machine, e.program, e.component, e.kind, e.channel, e.bytes.size()});
    }
    std::vector<Seen> of(EventKind kind) const {
        std::vector<Seen> out;
        std::copy_if(events.begin(), events.end(), std::back_inserter(out),
                     [&](const Seen& s) { return s.kind == kind; });
        return out;
    }
};

std::vector<std::byte> payload(std::size_t size, std::uint32_t tag) {
    std::vector<std::byte> out(size);
    for (std::size_t i = 0; i < size; ++i) {
        out[i] = static_cast<std::byte>((tag + i) & 0xFF);
    }
    return out;
}

struct Counts {
    std::uint64_t sent = 0;
    std::uint64_t received = 0;
    std::vector<std::uint32_t> order;  // tags in arrival order
};

// Sends `count` datagrams, `per_step` each step, `gap_ns` apart in steps, to the receiver.
struct Sender {
    Clock& clock;
    Program& program;
    UdpSocket socket;
    Endpoint to;
    Counts& counts;
    std::uint64_t count;
    std::uint64_t per_step;
    std::size_t size;
    std::int64_t gap_ns;
    StepResult step() {
        for (std::uint64_t i = 0; i < per_step && counts.sent < count; ++i) {
            const auto bytes = payload(size, static_cast<std::uint32_t>(counts.sent));
            std::array<std::byte, 4> tag{};
            const auto t = static_cast<std::uint32_t>(counts.sent);
            std::memcpy(tag.data(), &t, sizeof t);
            std::vector<std::byte> out(bytes);
            std::copy(tag.begin(), tag.end(), out.begin());
            (void)socket.send(to, out);
            ++counts.sent;
        }
        if (counts.sent == count) {
            return {StepResult::Kind::idle, 0};
        }
        return {StepResult::Kind::wake_at,
                clock.now() + static_cast<Ticks>(gap_ns) * clock.ticks_per_second() / 1'000'000'000};
    }
};

// Drains its socket every step, recording each datagram's tag.
struct Receiver {
    Clock& clock;
    UdpSocket socket;
    Counts& counts;
    std::array<std::array<std::byte, 2048>, 32> storage{};
    StepResult step() {
        std::array<Datagram, 32> slots{};
        for (std::size_t i = 0; i < slots.size(); ++i) {
            slots[i].buffer = storage[i];
        }
        (void)clock.now();
        auto got = socket.receive_batch(slots);
        for (std::size_t i = 0; got && i < *got; ++i) {
            std::uint32_t tag = 0;
            std::memcpy(&tag, slots[i].buffer.data(), sizeof tag);
            counts.order.push_back(tag);
            ++counts.received;
        }
        return {StepResult::Kind::idle, 0};
    }
};

struct PairConfig {
    Counts* counts;
    std::uint64_t count;
    std::uint64_t per_step;
    std::size_t size;
    std::int64_t gap_ns;
    Machine* receiver_machine;
    World* world;
    bool receiver_reads;
    bool register_wake = true;
};

// The receiver's program, on its own machine; binds port 9000.
std::expected<void, Error> assemble_receiver(Machine& m, Runner& r, const PairConfig& c) {
    auto socket = m.udp(Endpoint{0, 9000});
    if (!socket) {
        return std::unexpected(socket.error());
    }
    if (c.receiver_reads) {
        const WakeId id = socket->wake_id();
        auto& rec = r.emplace<Receiver>(Placement::off_path, 0, m.clock(), std::move(*socket), *c.counts);
        if (c.register_wake) {
            r.wake_on(rec, id);
        }
    } else {
        // Holds the socket without reading, so its buffer fills.
        struct Holder {
            Clock& clock;
            UdpSocket socket;
            StepResult step() {
                (void)clock.now();
                return {StepResult::Kind::wake_at, ~Ticks{0}};
            }
        };
        r.emplace<Holder>(Placement::off_path, 0, m.clock(), std::move(*socket));
    }
    return {};
}

std::expected<void, Error> assemble_sender(Machine& m, Runner& r, const PairConfig& c) {
    auto socket = m.udp(Endpoint{0, 0});
    if (!socket) {
        return std::unexpected(socket.error());
    }
    r.emplace<Sender>(Placement::off_path, 0, m.clock(), r.program(), std::move(*socket),
                      Endpoint{c.world->address(*c.receiver_machine), 9000}, *c.counts, c.count,
                      c.per_step, c.size, c.gap_ns);
    return {};
}

TEST(Network, LossAndDuplicationWithinBounds) {
    Counts counts;
    Recorder recorder;
    World world(WorldConfig{testkit::seed(), 200 * second, &recorder, nullptr});
    Machine& a = world.add_machine("a");
    Machine& b = world.add_machine("b");
    world.set_link(a, b, LinkSettings{10 * us, 0, 10'000, 10'000});
    PairConfig c{&counts, 1'000'000, 100, 16, 100 * us, &b, &world, true};
    world.start(b, "rx", assemble_receiver, c);
    world.start(a, "tx", assemble_sender, c);
    testkit::run_world(world);
    ASSERT_EQ(counts.sent, 1'000'000U);
    const auto lost = static_cast<double>(std::count_if(recorder.events.begin(), recorder.events.end(),
        [](const Seen& s) { return s.kind == EventKind::drop && s.channel == 1; }));
    const auto deliveries = static_cast<double>(recorder.of(EventKind::delivery).size());
    const double duplicated = deliveries - (1e6 - lost);
    const double n = 1e6, p = 0.01;
    const double sigma = std::sqrt(n * p * (1 - p));
    EXPECT_NEAR(lost, n * p, 5 * sigma);
    EXPECT_NEAR(duplicated, (n - lost) * p, 5 * sigma);
    EXPECT_EQ(static_cast<double>(counts.received), deliveries);
}

TEST(Network, BufferHolds221SmallAnd92Large) {
    for (const auto [size, expected] : {std::pair<std::size_t, std::uint64_t>{60, 221},
                                        std::pair<std::size_t, std::uint64_t>{1400, 92}}) {
        Counts counts;
        Recorder recorder;
        World world(WorldConfig{testkit::seed(), second, &recorder, nullptr});
        Machine& a = world.add_machine("a");
        Machine& b = world.add_machine("b");
        world.set_link(a, b, LinkSettings{10 * us, 0, 0, 0});
        PairConfig c{&counts, 300, 300, size, ms, &b, &world, false};
        world.start(b, "rx", assemble_receiver, c);
        world.start(a, "tx", assemble_sender, c);
        testkit::run_world(world);
        EXPECT_EQ(recorder.of(EventKind::delivery).size(), expected) << "payload " << size;
        EXPECT_EQ(recorder.of(EventKind::drop).size(), 300 - expected) << "payload " << size;
    }
}

TEST(Network, ArrivesAfterLinkDelay) {
    Counts counts;
    Recorder recorder;
    World world(WorldConfig{testkit::seed(), second, &recorder, nullptr});
    Machine& a = world.add_machine("a");
    Machine& b = world.add_machine("b");
    world.set_link(a, b, LinkSettings{50 * us, 0, 0, 0});
    PairConfig c{&counts, 10, 1, 16, ms, &b, &world, true};
    world.start(b, "rx", assemble_receiver, c);
    world.start(a, "tx", assemble_sender, c);
    testkit::run_world(world);
    const auto sends = recorder.of(EventKind::send);
    const auto deliveries = recorder.of(EventKind::delivery);
    ASSERT_EQ(sends.size(), 10U);
    ASSERT_EQ(deliveries.size(), 10U);
    for (std::size_t i = 0; i < sends.size(); ++i) {
        EXPECT_EQ(deliveries[i].time - sends[i].time, 50 * us);
    }
}

TEST(Network, RegisteredDataWakesAtOnce) {
    Counts counts;
    Recorder recorder;
    World world(WorldConfig{testkit::seed(), second, &recorder, nullptr});
    Machine& a = world.add_machine("a");
    Machine& b = world.add_machine("b");
    world.set_link(a, b, LinkSettings{50 * us, 0, 0, 0});
    PairConfig c{&counts, 5, 1, 16, 100 * ms, &b, &world, true};
    world.start(b, "rx", assemble_receiver, c);
    world.start(a, "tx", assemble_sender, c);
    testkit::run_world(world);
    ASSERT_EQ(counts.received, 5U);
    // The receiver idles 1 ms at a time; data must step it at the delivery, not at its next idle.
    for (const Seen& d : recorder.of(EventKind::delivery)) {
        const auto next = std::find_if(recorder.events.begin(), recorder.events.end(), [&](const Seen& s) {
            return s.kind == EventKind::step_start && s.machine == d.machine && s.time >= d.time;
        });
        ASSERT_NE(next, recorder.events.end());
        EXPECT_LT(next->time - d.time, 30 * us) << "freezes aside, the step follows the delivery";
    }
}

// Reads the clock, sends once, reads again, and records both readings.
struct CostProbe {
    Clock& clock;
    Program& program;
    UdpSocket socket;
    Endpoint to;
    std::array<Ticks, 2>& readings;
    StepResult step() {
        readings[0] = clock.now();
        (void)socket.send(to, payload(16, 0));
        readings[1] = clock.now();
        program.stop(0);
        return {StepResult::Kind::idle, 0};
    }
};

struct ProbeConfig {
    std::array<Ticks, 2>* readings;
};

std::expected<void, Error> assemble_probe(Machine& m, Runner& r, const ProbeConfig& c) {
    auto socket = m.udp(Endpoint{0, 0});
    const Endpoint to = socket->local();
    r.emplace<CostProbe>(Placement::off_path, 0, m.clock(), r.program(), std::move(*socket), to,
                         *c.readings);
    return {};
}

TEST(Network, StepCostAdvancesClock) {
    std::array<Ticks, 2> readings{};
    const std::uint64_t seed = testkit::seed();
    World world(WorldConfig{seed, second, nullptr, nullptr});
    Machine& a = world.add_machine("a");
    world.start(a, "p", assemble_probe, ProbeConfig{&readings});
    testkit::run_world(world);
    // 3.1 us at this machine's own rate, to within the one tick a rounded down counter can lose.
    const auto expected = static_cast<std::int64_t>(
        static_cast<unsigned __int128>(3'100) * MachineClock(seed, 0).rate() / 1'000'000'000U);
    const auto spent = static_cast<std::int64_t>(readings[1] - readings[0]);
    EXPECT_GE(spent, expected - 1);
    EXPECT_LE(spent, expected + 1);
}

TEST(Network, ReceiveCosts) {
    for (const auto [batch, expected_ns] : {std::pair<std::uint64_t, std::int64_t>{1, 1030},
                                            std::pair<std::uint64_t, std::int64_t>{8, 8 * 410}}) {
        Counts counts;
        Recorder recorder;
        World world(WorldConfig{testkit::seed(), second, &recorder, nullptr});
        Machine& a = world.add_machine("a");
        Machine& b = world.add_machine("b");
        world.set_link(a, b, LinkSettings{10 * us, 0, 0, 0});
        // Not woken by data: it idles 1 ms and then finds every datagram waiting.
        PairConfig c{&counts, batch, batch, 16, ms, &b, &world, true, false};
        world.start(b, "rx", assemble_receiver, c);
        world.start(a, "tx", assemble_sender, c);
        testkit::run_world(world);
        // The receiver's step that took the whole batch lasts the base 1 us plus the receive charge.
        bool checked = false;
        std::int64_t start = 0;
        std::uint64_t received = 0;
        for (const Seen& s : recorder.events) {
            if (s.machine != 1 || s.program != 0) {
                continue;
            }
            if (s.kind == EventKind::step_start) {
                start = s.time;
                received = 0;
            } else if (s.kind == EventKind::receive) {
                ++received;
            } else if (s.kind == EventKind::step_end && received == batch) {
                EXPECT_EQ(s.time - start, 1'000 + expected_ns) << "batch " << batch;
                checked = true;
            }
        }
        EXPECT_TRUE(checked);
    }
}

TEST(Network, ReorderingByJitter) {
    Counts counts;
    World world(WorldConfig{testkit::seed(), second, nullptr, nullptr});
    Machine& a = world.add_machine("a");
    Machine& b = world.add_machine("b");
    world.set_link(a, b, LinkSettings{100 * us, 25 * us, 0, 0});
    PairConfig c{&counts, 1000, 1, 16, us, &b, &world, true};
    world.start(b, "rx", assemble_receiver, c);
    world.start(a, "tx", assemble_sender, c);
    testkit::run_world(world);
    ASSERT_EQ(counts.received, 1000U);
    EXPECT_FALSE(std::is_sorted(counts.order.begin(), counts.order.end()));
}

TEST(Network, SelfLinkIsPerfect) {
    Counts counts;
    Recorder recorder;
    World world(WorldConfig{testkit::seed(), 10 * second, &recorder, nullptr});
    Machine& a = world.add_machine("a");
    PairConfig c{&counts, 10'000, 10, 16, 10 * us, &a, &world, true};
    world.start(a, "rx", assemble_receiver, c);
    world.start(a, "tx", assemble_sender, c);
    testkit::run_world(world);
    EXPECT_EQ(counts.received, 10'000U);
    EXPECT_TRUE(recorder.of(EventKind::drop).empty());
    const auto sends = recorder.of(EventKind::send);
    const auto deliveries = recorder.of(EventKind::delivery);
    ASSERT_EQ(sends.size(), deliveries.size());
    EXPECT_EQ(deliveries.front().time - sends.front().time, 5 * us);
}

// Sends to its own socket from assemble, outside any step, then receives it.
std::expected<void, Error> assemble_self_send(Machine& m, Runner& r, const PairConfig& c) {
    auto socket = m.udp(Endpoint{0, 0});
    if (!socket) {
        return std::unexpected(socket.error());
    }
    const auto sent = socket->send(socket->local(), payload(16, 0));
    if (!sent || !*sent) {
        return std::unexpected(Error{Error::Kind::io, Error::Operation::send, 0});
    }
    const WakeId id = socket->wake_id();
    auto& rec = r.emplace<Receiver>(Placement::off_path, 0, m.clock(), std::move(*socket), *c.counts);
    r.wake_on(rec, id);
    return {};
}

TEST(Network, SendOutsideAStep) {
    Counts counts;
    World world(WorldConfig{testkit::seed(), 10 * ms, nullptr, nullptr});
    Machine& a = world.add_machine("a");
    PairConfig c{&counts, 0, 0, 0, 0, &a, &world, true};
    world.start(a, "p", assemble_self_send, c);
    const RunResult result = testkit::run_world(world);
    EXPECT_TRUE(result.passed);
    EXPECT_EQ(counts.received, 1U);
}

// Takes one datagram per step and asks to sleep far ahead: unread data must still step it.
struct OneAtATime {
    Clock& clock;
    UdpSocket socket;
    Counts& counts;
    std::array<std::byte, 2048> storage{};
    StepResult step() {
        std::array<Datagram, 1> slot{Datagram{storage, 0, 0, {}}};
        const auto got = socket.receive_batch(slot);
        counts.received += got ? *got : 0;
        return {StepResult::Kind::wake_at, clock.now() + clock.ticks_per_second() * 100};
    }
};

std::expected<void, Error> assemble_one_at_a_time(Machine& m, Runner& r, const PairConfig& c) {
    auto socket = m.udp(Endpoint{0, 9000});
    if (!socket) {
        return std::unexpected(socket.error());
    }
    const WakeId id = socket->wake_id();
    auto& rec = r.emplace<OneAtATime>(Placement::off_path, 0, m.clock(), std::move(*socket), *c.counts);
    r.wake_on(rec, id);
    return {};
}

TEST(Network, UnreadDataKeepsAComponentReady) {
    Counts counts;
    World world(WorldConfig{testkit::seed(), 10 * ms, nullptr, nullptr});
    Machine& a = world.add_machine("a");
    Machine& b = world.add_machine("b");
    // Every datagram is duplicated with no jitter, so two copies wait together and the receiver,
    // taking one per step, has data left after each step that only the unread rule wakes it for.
    world.set_link(a, b, LinkSettings{10 * us, 0, 0, 1'000'000});
    PairConfig c{&counts, 3, 3, 16, ms, &b, &world, true};
    world.start(b, "rx", assemble_one_at_a_time, c);
    world.start(a, "tx", assemble_sender, c);
    testkit::run_world(world);
    EXPECT_EQ(counts.received, 6U);
}

// Records each datagram's kernel time.
struct TimeTaker {
    Clock& clock;
    UdpSocket socket;
    std::vector<std::int64_t>& times;
    std::array<std::byte, 2048> storage{};
    StepResult step() {
        std::array<Datagram, 1> slot{Datagram{storage, 0, 0, {}}};
        (void)clock.now();
        const auto got = socket.receive_batch(slot);
        if (got && *got == 1) {
            times.push_back(slot[0].kernel_time);
        }
        return {StepResult::Kind::idle, 0};
    }
};

struct TimeConfig {
    std::vector<std::int64_t>* times;
};

std::expected<void, Error> assemble_time_taker(Machine& m, Runner& r, const TimeConfig& c) {
    auto socket = m.udp(Endpoint{0, 9000});
    const WakeId id = socket->wake_id();
    auto& t = r.emplace<TimeTaker>(Placement::off_path, 0, m.clock(), std::move(*socket), *c.times);
    r.wake_on(t, id);
    return {};
}

TEST(Network, KernelTimeIsTakenAtDelivery) {
    Counts counts;
    Recorder recorder;
    std::vector<std::int64_t> times;
    const std::uint64_t seed = testkit::seed();
    World world(WorldConfig{seed, second, &recorder, nullptr});
    Machine& a = world.add_machine("a");
    Machine& b = world.add_machine("b");
    world.set_link(a, b, LinkSettings{50 * us, 0, 0, 0});
    world.start(b, "rx", assemble_time_taker, TimeConfig{&times});
    PairConfig c{&counts, 5, 1, 16, 3 * ms, &b, &world, true};
    world.start(a, "tx", assemble_sender, c);
    testkit::run_world(world);
    const auto deliveries = recorder.of(EventKind::delivery);
    ASSERT_EQ(times.size(), 5U);
    ASSERT_EQ(deliveries.size(), 5U);
    const MachineClock clock(seed, 1);
    for (std::size_t i = 0; i < times.size(); ++i) {
        EXPECT_EQ(times[i], clock.kernel_time_at(deliveries[i].time));
    }
}

TEST(Network, SetLinkRejectsBadSettings) {
    World world(WorldConfig{testkit::seed(), second, nullptr, nullptr});
    Machine& a = world.add_machine("a");
    Machine& b = world.add_machine("b");
    EXPECT_DEATH(world.set_link(a, b, LinkSettings{-1, 0, 0, 0}), "link");
    EXPECT_DEATH(world.set_link(a, b, LinkSettings{10, -1, 0, 0}), "link");
    EXPECT_DEATH(world.set_link(a, b, LinkSettings{10, 0, 1'000'001, 0}), "link");
}

// Binds every ephemeral port, 1,000 a step as a real component would spread work, then one more.
struct PortHog {
    Clock& clock;
    Program& program;
    Machine& machine;
    std::vector<UdpSocket> held{};
    StepResult step() {
        (void)clock.now();
        for (int i = 0; i < 1000 && held.size() < 28'232; ++i) {
            auto socket = machine.udp(Endpoint{0, 0});
            if (!socket) {
                program.stop(10);
                return {StepResult::Kind::idle, 0};
            }
            held.push_back(std::move(*socket));
        }
        if (held.size() == 28'232) {
            const auto one_more = machine.udp(Endpoint{0, 0});
            program.stop(!one_more && one_more.error().kind == Error::Kind::address_in_use ? 0 : 11);
        }
        return {StepResult::Kind::worked, 0};
    }
};

std::expected<void, Error> assemble_port_hog(Machine& m, Runner& r, const PairConfig&) {
    r.emplace<PortHog>(Placement::off_path, 0, m.clock(), r.program(), m);
    return {};
}

TEST(Network, EphemeralPortsRunOutWithAnError) {
    Counts counts;
    World world(WorldConfig{testkit::seed(), second, nullptr, nullptr});
    Machine& a = world.add_machine("a");
    PairConfig c{&counts, 0, 0, 0, 0, &a, &world, true};
    world.start(a, "p", assemble_port_hog, c);
    EXPECT_EQ(testkit::run_world(world).exits[0].code, 0);
}

// Sends to an address no machine has: the datagram is dropped as having no socket.
struct Stray {
    Clock& clock;
    Program& program;
    UdpSocket socket;
    StepResult step() {
        (void)clock.now();
        (void)socket.send(Endpoint{0x0A00'0063, 9000}, payload(16, 0));  // 10.0.0.99
        program.stop(0);
        return {StepResult::Kind::idle, 0};
    }
};

std::expected<void, Error> assemble_stray(Machine& m, Runner& r, const PairConfig&) {
    auto socket = m.udp(Endpoint{0, 0});
    if (!socket) {
        return std::unexpected(socket.error());
    }
    r.emplace<Stray>(Placement::off_path, 0, m.clock(), r.program(), std::move(*socket));
    return {};
}

TEST(Network, SendToNoMachineIsDropped) {
    Recorder recorder;
    World world(WorldConfig{testkit::seed(), 10 * ms, &recorder, nullptr});
    Machine& a = world.add_machine("a");
    Counts counts;
    world.start(a, "p", assemble_stray, PairConfig{&counts, 0, 0, 0, 0, &a, &world, false});
    EXPECT_TRUE(testkit::run_world(world).passed);
    const auto drops = recorder.of(EventKind::drop);
    ASSERT_EQ(drops.size(), 1U);
    EXPECT_EQ(drops[0].channel, 2U);  // no socket
}

// Keeps every send's bytes as the observer saw them.
struct ByteChecker final : SeamObserver {
    std::uint64_t sends = 0;
    std::uint64_t wrong = 0;
    void on_event(const SeamEvent& e) override {
        if (e.kind != EventKind::send) {
            return;
        }
        std::uint32_t tag = 0;
        std::memcpy(&tag, e.bytes.data(), sizeof tag);
        const auto expected = payload(e.bytes.size(), tag);
        if (!std::equal(e.bytes.begin() + 4, e.bytes.end(), expected.begin() + 4)) {
            ++wrong;
        }
        ++sends;
    }
};

// 2,000 sends of 1,400 bytes in steps of 1,000: well over a mebibyte of payloads waits for the
// observer at once, so the held payloads are compacted while some are still held; every send must
// still reach the observer with its own bytes.
TEST(Network, ObserverSeesEveryPayloadAfterCompaction) {
    ByteChecker checker;
    Counts counts;
    World world(WorldConfig{testkit::seed(), 10 * second, &checker, nullptr});
    Machine& a = world.add_machine("a");
    Machine& b = world.add_machine("b");
    world.set_link(a, b, LinkSettings{10 * us, 0, 0, 0});
    PairConfig c{&counts, 2000, 1000, 1400, ms, &b, &world, true};
    world.start(b, "rx", assemble_receiver, c);
    world.start(a, "tx", assemble_sender, c);
    testkit::run_world(world);
    EXPECT_EQ(checker.sends, 2000U);
    EXPECT_EQ(checker.wrong, 0U);
}

struct SourcesConfig {
    Endpoint listener;
    Endpoint peer;
    std::vector<Endpoint>* sources;
};

// Records the source of every datagram it receives.
struct SourceRecorder {
    UdpSocket socket;
    std::vector<Endpoint>& sources;
    std::array<std::byte, 64> storage{};
    StepResult step() {
        std::array<Datagram, 1> slot{Datagram{storage, 0, 0, {}}};
        const auto got = socket.receive_batch(slot);
        if (got && *got == 1) {
            sources.push_back(slot[0].source);
        }
        return {StepResult::Kind::idle, 0};
    }
};

std::expected<void, Error> assemble_connected_listener(Machine& m, Runner& r, const SourcesConfig& c) {
    auto socket = m.udp(Endpoint{0, 9000});
    if (!socket) {
        return std::unexpected(socket.error());
    }
    if (const auto connected = socket->connect(c.peer); !connected) {
        return std::unexpected(connected.error());
    }
    const WakeId id = socket->wake_id();
    auto& rec = r.emplace<SourceRecorder>(Placement::off_path, 0, std::move(*socket), *c.sources);
    r.wake_on(rec, id);
    return {};
}

// Sends one datagram from port 7000 to the listener, from assemble, and keeps the socket.
std::expected<void, Error> assemble_port_7000_sender(Machine& m, Runner& r, const SourcesConfig& c) {
    auto socket = m.udp(Endpoint{0, 7000});
    if (!socket) {
        return std::unexpected(socket.error());
    }
    const auto sent = socket->send(c.listener, payload(8, 0));
    if (!sent || !*sent) {
        return std::unexpected(Error{Error::Kind::io, Error::Operation::send, 0});
    }
    struct Holder {
        Clock& clock;
        UdpSocket socket;
        StepResult step() {
            (void)clock.now();
            return {StepResult::Kind::wake_at, ~Ticks{0}};
        }
    };
    r.emplace<Holder>(Placement::off_path, 0, m.clock(), std::move(*socket));
    return {};
}

// The same port on another machine is not the peer: a connected socket matches address and port.
TEST(Network, ConnectedSocketMatchesAddressAndPort) {
    std::vector<Endpoint> sources;
    World world(WorldConfig{testkit::seed(), 100 * ms, nullptr, nullptr});
    Machine& a = world.add_machine("a");
    Machine& b = world.add_machine("b");
    Machine& c = world.add_machine("c");
    world.set_link(b, a, LinkSettings{50 * us, 0, 0, 0});
    world.set_link(c, a, LinkSettings{50 * us, 0, 0, 0});
    const SourcesConfig config{Endpoint{world.address(a), 9000}, Endpoint{world.address(b), 7000}, &sources};
    world.start(a, "listener", assemble_connected_listener, config);
    world.start(b, "peer", assemble_port_7000_sender, config);
    world.start(c, "other", assemble_port_7000_sender, config);
    testkit::run_world(world);
    const std::vector<Endpoint> want{config.peer};
    EXPECT_EQ(sources, want);
}

}  // namespace
}  // namespace darkstar::platform
