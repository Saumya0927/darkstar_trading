// The seam's contract, built against each platform: UDP sockets.
#include "darkstar/platform/Machine.h"
#include "darkstar/platform/Runner.h"
#include "darkstar/testkit/Cores.h"
#include "darkstar/testkit/RunProgram.h"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace darkstar::platform {
namespace {

struct NoConfig {};

constexpr int took_too_long = 21;

std::vector<std::byte> pattern(std::size_t size, std::uint32_t tag) {
    std::vector<std::byte> out(size);
    for (std::size_t i = 0; i < size; ++i) {
        out[i] = static_cast<std::byte>((std::size_t{tag} * 31 + i) & 0xFF);
    }
    return out;
}

std::uint32_t size_of(std::uint32_t tag) { return 1 + (tag * 14) % 1400; }

// Sends 100 datagrams of 1 to 1,400 bytes from one socket to another, at most 10 in flight,
// and checks each arrives once, whole, with a kernel time and the sender as its source.
struct OnceWhole {
    Clock& clock;
    Program& program;
    UdpSocket sender;
    UdpSocket receiver;
    std::uint32_t own_address;
    std::uint32_t sent = 0;
    std::uint32_t received = 0;
    std::array<int, 100> seen{};
    std::array<std::array<std::byte, 2048>, 8> storage{};
    int steps = 0;

    StepResult step() {
        if (++steps > 100'000) {
            program.stop(took_too_long);
            return {StepResult::Kind::idle, 0};
        }
        if (sender.local().address != own_address || sender.local().port == 0) {
            program.stop(10);
            return {StepResult::Kind::idle, 0};
        }
        while (sent < 100 && sent - received < 10) {
            const auto bytes = pattern(size_of(sent), sent);
            auto ok = sender.send(receiver.local(), bytes);
            if (!ok) {
                program.stop(11);
                return {StepResult::Kind::idle, 0};
            }
            if (!*ok) {
                break;
            }
            ++sent;
        }
        std::array<Datagram, 8> slots{};
        for (std::size_t i = 0; i < slots.size(); ++i) {
            slots[i].buffer = storage[i];
        }
        auto got = receiver.receive_batch(slots);
        if (!got) {
            program.stop(12);
            return {StepResult::Kind::idle, 0};
        }
        for (std::size_t i = 0; i < *got; ++i) {
            const Datagram& d = slots[i];
            std::uint32_t found = 100;
            for (std::uint32_t t = 0; t < 100; ++t) {
                if (size_of(t) == d.size && std::to_integer<std::uint32_t>(d.buffer[0]) ==
                                                ((t * 31) & 0xFF)) {
                    found = t;
                    break;
                }
            }
            if (found == 100 || d.kernel_time <= 0 || d.source.address != sender.local().address ||
                d.source.port != sender.local().port) {
                program.stop(13);
                return {StepResult::Kind::idle, 0};
            }
            const auto expected = pattern(size_of(found), found);
            if (!std::equal(expected.begin(), expected.end(), d.buffer.begin())) {
                program.stop(14);
                return {StepResult::Kind::idle, 0};
            }
            if (++seen[found] > 1) {
                program.stop(15);
                return {StepResult::Kind::idle, 0};
            }
            ++received;
        }
        if (received == 100) {
            program.stop(0);
        }
        return {StepResult::Kind::idle, 0};
    }
};

std::expected<void, Error> assemble_once_whole(Machine& machine, Runner& runner, const NoConfig&) {
    const std::uint32_t own = testkit::local_address(machine);
    auto sender = machine.udp(Endpoint{own, 0});
    auto receiver = machine.udp(Endpoint{own, 0});
    if (!sender || !receiver) {
        return std::unexpected(sender ? receiver.error() : sender.error());
    }
    const WakeId id = receiver->wake_id();
    auto& c = runner.emplace<OnceWhole>(Placement::off_path, testkit::first_allowed_core(),
                                        machine.clock(), runner.program(), std::move(*sender),
                                        std::move(*receiver), own);
    runner.wake_on(c, id);
    return {};
}

TEST(UdpContract, DatagramArrivesOnceWholeWithKernelTime) {
    EXPECT_EQ(testkit::run_program(assemble_once_whole, NoConfig{}, {.perfect_network = true}), 0);
}

// Receives with nothing waiting: returns 0 at once, not an error and not a wait.
struct EmptyReceiver {
    Clock& clock;
    Program& program;
    UdpSocket socket;
    StepResult step() {
        std::array<std::byte, 64> storage{};
        std::array<Datagram, 1> slots{Datagram{storage, 0, 0, {}}};
        const Ticks before = clock.now();
        auto got = socket.receive_batch(slots);
        const Ticks spent = clock.now() - before;
        if (!got || *got != 0) {
            program.stop(10);
        } else if (spent > clock.ticks_per_second() / 1000) {
            program.stop(11);
        } else {
            program.stop(0);
        }
        return {StepResult::Kind::idle, 0};
    }
};

std::expected<void, Error> assemble_empty(Machine& machine, Runner& runner, const NoConfig&) {
    auto socket = machine.udp(Endpoint{testkit::local_address(machine), 0});
    if (!socket) {
        return std::unexpected(socket.error());
    }
    runner.emplace<EmptyReceiver>(Placement::off_path, testkit::first_allowed_core(),
                                  machine.clock(), runner.program(), std::move(*socket));
    return {};
}

TEST(UdpContract, EmptyReceiveReturnsZeroAtOnce) {
    EXPECT_EQ(testkit::run_program(assemble_empty, NoConfig{}), 0);
}

// Sends 100 bytes, then 3,000 bytes, then 100 more, into 2,048 byte slots: the two short
// datagrams arrive with exactly their bytes, in order, and the long one is dropped and counted.
struct Oversize {
    Program& program;
    UdpSocket sender;
    UdpSocket receiver;
    bool sent = false;
    int steps = 0;
    std::vector<std::vector<std::byte>> got{};
    std::array<std::array<std::byte, 2048>, 4> storage{};
    StepResult step() {
        if (!sent) {
            for (const auto& bytes : {pattern(100, 2), pattern(3000, 1), pattern(100, 4)}) {
                const auto ok = sender.send(receiver.local(), bytes);
                if (!ok || !*ok) {
                    program.stop(10);
                    return {StepResult::Kind::idle, 0};
                }
            }
            sent = true;
        }
        std::array<Datagram, 4> slots{};
        for (std::size_t i = 0; i < slots.size(); ++i) {
            slots[i].buffer = storage[i];
        }
        const auto n = receiver.receive_batch(slots);
        if (!n) {
            program.stop(11);
            return {StepResult::Kind::idle, 0};
        }
        for (std::size_t i = 0; i < *n; ++i) {
            got.emplace_back(slots[i].buffer.begin(), slots[i].buffer.begin() + slots[i].size);
        }
        if (got.size() >= 2) {
            const bool exact = got.size() == 2 && got[0] == pattern(100, 2) && got[1] == pattern(100, 4);
            program.stop(exact && receiver.truncated() == 1 ? 0 : 12);
        } else if (++steps > 10'000) {
            program.stop(took_too_long);
        }
        return {StepResult::Kind::idle, 0};
    }
};

std::expected<void, Error> assemble_oversize(Machine& machine, Runner& runner, const NoConfig&) {
    const std::uint32_t own = testkit::local_address(machine);
    auto sender = machine.udp(Endpoint{own, 0});
    auto receiver = machine.udp(Endpoint{own, 0});
    if (!sender || !receiver) {
        return std::unexpected(Error{Error::Kind::invalid, Error::Operation::bind, 0});
    }
    const WakeId id = receiver->wake_id();
    auto& c = runner.emplace<Oversize>(Placement::off_path, testkit::first_allowed_core(),
                                       runner.program(), std::move(*sender), std::move(*receiver));
    runner.wake_on(c, id);
    return {};
}

TEST(UdpContract, OversizeDatagramIsDroppedAndCounted) {
    EXPECT_EQ(testkit::run_program(assemble_oversize, NoConfig{}, {.perfect_network = true}), 0);
}

// Sends to a port nobody has bound: the send succeeds and later receives return 0.
struct NobodyListening {
    Program& program;
    UdpSocket socket;
    Endpoint nobody;
    int receives = 0;
    StepResult step() {
        if (receives == 0) {
            auto ok = socket.send(nobody, pattern(32, 3));
            if (!ok || !*ok) {
                program.stop(10);
                return {StepResult::Kind::idle, 0};
            }
        }
        std::array<std::byte, 64> storage{};
        std::array<Datagram, 1> slots{Datagram{storage, 0, 0, {}}};
        auto got = socket.receive_batch(slots);
        if (!got || *got != 0) {
            program.stop(11);
        } else if (++receives == 10) {
            program.stop(0);
        }
        return {StepResult::Kind::idle, 0};
    }
};

std::expected<void, Error> assemble_nobody(Machine& machine, Runner& runner, const NoConfig&) {
    const std::uint32_t own = testkit::local_address(machine);
    // The sender is bound first, so the probe's port, freed below, can never be the sender's.
    auto socket = machine.udp(Endpoint{own, 0});
    if (!socket) {
        return std::unexpected(socket.error());
    }
    Endpoint nobody{};
    {
        auto probe = machine.udp(Endpoint{own, 0});
        if (!probe) {
            return std::unexpected(probe.error());
        }
        nobody = probe->local();
    }  // closed here, so nothing listens on that port
    runner.emplace<NobodyListening>(Placement::off_path, testkit::first_allowed_core(),
                                    runner.program(), std::move(*socket), nobody);
    return {};
}

TEST(UdpContract, SendToUnboundPortIsSilent) {
    EXPECT_EQ(testkit::run_program(assemble_nobody, NoConfig{}), 0);
}

// Receives into a different set of buffers on every call: each datagram lands in the buffers of
// the call that took it, never in buffers an earlier call used.
struct AlternatingBuffers {
    Program& program;
    UdpSocket sender;
    UdpSocket receiver;
    std::uint32_t sent = 0;
    std::uint32_t received = 0;
    int steps = 0;
    std::array<std::array<std::array<std::byte, 2048>, 2>, 2> storage{};
    StepResult step() {
        if (sent < 20) {
            const auto ok = sender.send(receiver.local(), pattern(64, sent));
            if (!ok) {
                program.stop(10);
                return {StepResult::Kind::idle, 0};
            }
            sent += *ok ? 1 : 0;
        }
        auto& set = storage[static_cast<std::size_t>(steps++ % 2)];
        for (auto& buffer : set) {
            buffer.fill(std::byte{0xEE});
        }
        std::array<Datagram, 2> slots{Datagram{set[0], 0, 0, {}}, Datagram{set[1], 0, 0, {}}};
        const auto got = receiver.receive_batch(slots);
        for (std::size_t i = 0; got && i < *got; ++i) {
            const auto expected = pattern(64, received);
            if (slots[i].buffer.data() != set[i].data() ||
                !std::equal(expected.begin(), expected.end(), slots[i].buffer.begin())) {
                program.stop(11);
                return {StepResult::Kind::idle, 0};
            }
            ++received;
        }
        if (received == 20) {
            program.stop(0);
        } else if (steps > 100'000) {
            program.stop(took_too_long);
        }
        return {StepResult::Kind::idle, 0};
    }
};

std::expected<void, Error> assemble_alternating(Machine& machine, Runner& runner, const NoConfig&) {
    const std::uint32_t own = testkit::local_address(machine);
    auto sender = machine.udp(Endpoint{own, 0});
    auto receiver = machine.udp(Endpoint{own, 0});
    if (!sender || !receiver) {
        return std::unexpected(Error{Error::Kind::invalid, Error::Operation::bind, 0});
    }
    const WakeId id = receiver->wake_id();
    auto& c = runner.emplace<AlternatingBuffers>(Placement::off_path, testkit::first_allowed_core(),
                                                 runner.program(), std::move(*sender),
                                                 std::move(*receiver));
    runner.wake_on(c, id);
    return {};
}

TEST(UdpContract, ReceiveIntoDifferentBuffersEachCall) {
    EXPECT_EQ(testkit::run_program(assemble_alternating, NoConfig{}, {.perfect_network = true}), 0);
}

// Sends bursts of 1,000 datagrams of 60 bytes, one a step, to a socket nobody reads until the
// kernel drops some, then reads what the receive buffer kept: every datagram is either received or
// counted as dropped. Hosts differ in their default receive buffer, so one burst may all fit.
struct Burst {
    static constexpr int max_bursts = 100;  // fills a buffer of up to 96 MB at 964 bytes a datagram
    Clock& clock;
    Program& program;
    UdpSocket sender;
    UdpSocket receiver;
    std::uint64_t sent = 0;
    std::uint64_t received = 0;
    int bursts = 0;
    bool sending = true;
    int reads = 0;
    std::optional<Ticks> give_up_at{};  // set when the counts first disagree, to report late arrivals
    std::array<std::array<std::byte, 2048>, 32> storage{};
    void report(const char* when, std::uint64_t dropped) const {
        ADD_FAILURE() << "sent " << sent << ", received " << received << ", dropped " << dropped
                      << ", " << when;
    }
    StepResult step() {
        if (sending) {
            const auto bytes = pattern(60, 0);
            for (int i = 0; i < 1000; ++i) {
                const auto ok = sender.send(receiver.local(), bytes);
                if (!ok) {
                    program.stop(10);
                    return {StepResult::Kind::idle, 0};
                }
                sent += *ok ? 1 : 0;
            }
            const auto dropped = receiver.dropped();
            sending = dropped && *dropped == 0 && ++bursts < max_bursts;
            return {StepResult::Kind::idle, 0};
        }
        std::array<Datagram, 32> slots{};
        for (std::size_t i = 0; i < slots.size(); ++i) {
            slots[i].buffer = storage[i];
        }
        const auto got = receiver.receive_batch(slots);
        if (!got) {
            program.stop(11);
            return {StepResult::Kind::idle, 0};
        }
        received += *got;
        if (*got != 0 || ++reads < 3) {
            return {StepResult::Kind::idle, 0};
        }
        const auto dropped = receiver.dropped();
        const std::uint64_t lost = dropped ? *dropped : 0;
        if (!give_up_at) {
            if (dropped && lost > 0 && received + lost == sent) {
                program.stop(0);
                return {StepResult::Kind::idle, 0};
            }
            report("at the first empty read", lost);
            give_up_at = clock.now() + clock.ticks_per_second() / 10;
        } else if (clock.now() >= *give_up_at) {
            report("100 ms later", lost);
            program.stop(12);
        }
        return {StepResult::Kind::idle, 0};
    }
};

std::expected<void, Error> assemble_burst(Machine& machine, Runner& runner, const NoConfig&) {
    const std::uint32_t own = testkit::local_address(machine);
    auto sender = machine.udp(Endpoint{own, 0});
    auto receiver = machine.udp(Endpoint{own, 0});
    if (!sender || !receiver) {
        return std::unexpected(Error{Error::Kind::invalid, Error::Operation::bind, 0});
    }
    runner.emplace<Burst>(Placement::off_path, testkit::first_allowed_core(), machine.clock(),
                          runner.program(), std::move(*sender), std::move(*receiver));
    return {};
}

TEST(UdpContract, DropsAreCounted) {
    EXPECT_EQ(testkit::run_program(assemble_burst, NoConfig{}, {.perfect_network = true}), 0);
}

// Sends one datagram, waits 10 ms, sends another; their kernel receive times must be about 10 ms
// apart and read a plausible date, so the times are nanoseconds of a realtime clock.
struct TwoTimes {
    Clock& clock;
    Program& program;
    UdpSocket sender;
    UdpSocket receiver;
    int phase = 0;
    std::int64_t first = 0;
    std::array<std::byte, 2048> storage{};
    StepResult step() {
        const Ticks now = clock.now();
        std::array<Datagram, 1> slots{Datagram{storage, 0, 0, {}}};
        if (phase == 0 || phase == 2) {
            const auto ok = sender.send(receiver.local(), pattern(8, 0));
            if (!ok || !*ok) {
                program.stop(10);
                return {StepResult::Kind::idle, 0};
            }
            ++phase;
            return {StepResult::Kind::worked, 0};
        }
        const auto got = receiver.receive_batch(slots);
        if (!got) {
            program.stop(11);
            return {StepResult::Kind::idle, 0};
        }
        if (*got == 0) {
            return {StepResult::Kind::idle, 0};
        }
        if (phase == 1) {
            first = slots[0].kernel_time;
            phase = 2;
            return {StepResult::Kind::wake_at, now + clock.ticks_per_second() / 100};
        }
        const std::int64_t apart = slots[0].kernel_time - first;
        // A realtime clock reads between 2020 and 2050, which a wrong seconds scale would leave.
        constexpr std::int64_t year_2020 = 1'577'836'800LL * 1'000'000'000;
        constexpr std::int64_t year_2050 = 2'524'608'000LL * 1'000'000'000;
        const bool plausible = first > year_2020 && first < year_2050;
        program.stop(plausible && apart >= 5'000'000 && apart <= 50'000'000 ? 0 : 12);
        return {StepResult::Kind::idle, 0};
    }
};

std::expected<void, Error> assemble_two_times(Machine& machine, Runner& runner, const NoConfig&) {
    const std::uint32_t own = testkit::local_address(machine);
    auto sender = machine.udp(Endpoint{own, 0});
    auto receiver = machine.udp(Endpoint{own, 0});
    if (!sender || !receiver) {
        return std::unexpected(Error{Error::Kind::invalid, Error::Operation::bind, 0});
    }
    const WakeId id = receiver->wake_id();
    auto& c = runner.emplace<TwoTimes>(Placement::off_path, testkit::first_allowed_core(),
                                       machine.clock(), runner.program(), std::move(*sender),
                                       std::move(*receiver));
    runner.wake_on(c, id);
    return {};
}

TEST(UdpContract, KernelTimesAreNanoseconds) {
    EXPECT_EQ(testkit::run_program(assemble_two_times, NoConfig{}, {.perfect_network = true}), 0);
}

// A datagram longer than UDP allows (65,507 bytes over IPv4) is an error, not a silent drop.
struct TooLarge {
    Program& program;
    UdpSocket socket;
    StepResult step() {
        const auto sent = socket.send(socket.local(), pattern(65'508, 5));
        program.stop(sent ? 10 : 0);
        return {StepResult::Kind::idle, 0};
    }
};

std::expected<void, Error> assemble_too_large(Machine& machine, Runner& runner, const NoConfig&) {
    auto socket = machine.udp(Endpoint{testkit::local_address(machine), 0});
    if (!socket) {
        return std::unexpected(socket.error());
    }
    runner.emplace<TooLarge>(Placement::off_path, testkit::first_allowed_core(), runner.program(),
                             std::move(*socket));
    return {};
}

TEST(UdpContract, TooLargeDatagramIsAnError) {
    EXPECT_EQ(testkit::run_program(assemble_too_large, NoConfig{}), 0);
}

// A one byte datagram, named by its byte, and where it came from.
struct Heard {
    std::uint8_t tag;
    Endpoint source;
    bool operator==(const Heard&) const = default;
};

std::array<std::byte, 1> tagged(std::uint8_t tag) { return {std::byte{tag}}; }

// Everything waiting on the socket, in arrival order; nullopt if a receive fails.
std::optional<std::vector<Heard>> drain(UdpSocket& socket) {
    std::vector<Heard> out;
    std::array<std::array<std::byte, 64>, 8> storage{};
    for (;;) {
        std::array<Datagram, 8> slots{};
        for (std::size_t i = 0; i < slots.size(); ++i) {
            slots[i].buffer = storage[i];
        }
        const auto got = socket.receive_batch(slots);
        if (!got) {
            return std::nullopt;
        }
        if (*got == 0) {
            return out;
        }
        for (std::size_t i = 0; i < *got; ++i) {
            out.push_back(Heard{std::to_integer<std::uint8_t>(slots[i].buffer[0]), slots[i].source});
        }
    }
}

StepResult in_a_millisecond(Clock& clock) {
    return {StepResult::Kind::wake_at, clock.now() + clock.ticks_per_second() / 1000};
}

// A connected socket's send without an address goes to its peer; a send that names an address
// still goes there.
struct ConnectedSend {
    Clock& clock;
    Program& program;
    UdpSocket a;
    UdpSocket b;
    UdpSocket c;
    bool sent = false;
    StepResult step() {
        if (!sent) {
            sent = true;
            const bool ok = a.connect(b.local()).has_value() && a.send(tagged(1)).value_or(false) &&
                            a.send(c.local(), tagged(2)).value_or(false);
            if (!ok) {
                program.stop(10);
                return {StepResult::Kind::idle, 0};
            }
            return in_a_millisecond(clock);
        }
        const auto at_b = drain(b);
        const auto at_c = drain(c);
        if (!at_b || !at_c) {
            program.stop(11);
        } else {
            const std::vector<Heard> want_b{{1, a.local()}};
            const std::vector<Heard> want_c{{2, a.local()}};
            program.stop(*at_b == want_b && *at_c == want_c ? 0 : 12);
        }
        return {StepResult::Kind::idle, 0};
    }
};

std::expected<void, Error> assemble_connected_send(Machine& machine, Runner& runner, const NoConfig&) {
    const std::uint32_t own = testkit::local_address(machine);
    auto a = machine.udp(Endpoint{own, 0});
    auto b = machine.udp(Endpoint{own, 0});
    auto c = machine.udp(Endpoint{own, 0});
    if (!a || !b || !c) {
        return std::unexpected(Error{Error::Kind::invalid, Error::Operation::bind, 0});
    }
    runner.emplace<ConnectedSend>(Placement::off_path, testkit::first_allowed_core(), machine.clock(),
                                  runner.program(), std::move(*a), std::move(*b), std::move(*c));
    return {};
}

TEST(UdpContract, ConnectedSendGoesToThePeer) {
    EXPECT_EQ(testkit::run_program(assemble_connected_send, NoConfig{}, {.perfect_network = true}), 0);
}

// A connected socket hears only its peer: a datagram from anyone else is discarded on arrival and
// not counted as a drop, one that arrived before the connect stays, and a second connect moves
// the peer.
struct PeerOnly {
    Clock& clock;
    Program& program;
    UdpSocket a;
    UdpSocket b;
    UdpSocket c;
    UdpSocket d;
    int phase = 0;
    StepResult step() {
        const auto stop = [&](int code) {
            program.stop(code);
            return StepResult{StepResult::Kind::idle, 0};
        };
        switch (phase++) {
        case 0:
            if (!c.send(a.local(), tagged(1)).value_or(false)) {
                return stop(10);
            }
            return in_a_millisecond(clock);
        case 1:
            if (!a.connect(b.local()) || !c.send(a.local(), tagged(2)).value_or(false) ||
                !b.send(a.local(), tagged(3)).value_or(false)) {
                return stop(11);
            }
            return in_a_millisecond(clock);
        case 2: {
            const auto heard = drain(a);
            const std::vector<Heard> want{{1, c.local()}, {3, b.local()}};
            if (!heard || *heard != want) {
                return stop(12);
            }
            if (a.dropped().value_or(1) != 0) {
                return stop(13);
            }
            if (!a.connect(d.local()) || !b.send(a.local(), tagged(4)).value_or(false) ||
                !d.send(a.local(), tagged(5)).value_or(false)) {
                return stop(14);
            }
            return in_a_millisecond(clock);
        }
        default: {
            const auto heard = drain(a);
            const std::vector<Heard> want{{5, d.local()}};
            return stop(heard && *heard == want ? 0 : 15);
        }
        }
    }
};

std::expected<void, Error> assemble_peer_only(Machine& machine, Runner& runner, const NoConfig&) {
    const std::uint32_t own = testkit::local_address(machine);
    auto a = machine.udp(Endpoint{own, 0});
    auto b = machine.udp(Endpoint{own, 0});
    auto c = machine.udp(Endpoint{own, 0});
    auto d = machine.udp(Endpoint{own, 0});
    if (!a || !b || !c || !d) {
        return std::unexpected(Error{Error::Kind::invalid, Error::Operation::bind, 0});
    }
    runner.emplace<PeerOnly>(Placement::off_path, testkit::first_allowed_core(), machine.clock(),
                             runner.program(), std::move(*a), std::move(*b), std::move(*c),
                             std::move(*d));
    return {};
}

TEST(UdpContract, ConnectedSocketHearsOnlyItsPeer) {
    EXPECT_EQ(testkit::run_program(assemble_peer_only, NoConfig{}, {.perfect_network = true}), 0);
}

// A send without an address on a socket that has no peer is the caller's mistake.
struct NoPeer {
    Program& program;
    UdpSocket socket;
    StepResult step() {
        const auto sent = socket.send(tagged(1));
        program.stop(!sent && sent.error().kind == Error::Kind::invalid &&
                             sent.error().operation == Error::Operation::send
                         ? 0
                         : 10);
        return {StepResult::Kind::idle, 0};
    }
};

std::expected<void, Error> assemble_no_peer(Machine& machine, Runner& runner, const NoConfig&) {
    auto socket = machine.udp(Endpoint{testkit::local_address(machine), 0});
    if (!socket) {
        return std::unexpected(socket.error());
    }
    runner.emplace<NoPeer>(Placement::off_path, testkit::first_allowed_core(), runner.program(),
                           std::move(*socket));
    return {};
}

TEST(UdpContract, SendWithoutPeerIsAnError) {
    EXPECT_EQ(testkit::run_program(assemble_no_peer, NoConfig{}), 0);
}

// A peer that is not listening never shows as an error: the kernel's report of the refused
// datagram is neither a failed receive nor a failed send, and the send it would have failed still
// goes out once the peer listens.
struct ClosedPeer {
    Machine& machine;
    Clock& clock;
    Program& program;
    UdpSocket a;
    Endpoint closed;
    std::optional<UdpSocket> b{};
    int phase = 0;
    StepResult step() {
        const auto stop = [&](int code) {
            program.stop(code);
            return StepResult{StepResult::Kind::idle, 0};
        };
        switch (phase++) {
        case 0:
            if (!a.connect(closed) || !a.send(tagged(1)).value_or(false)) {
                return stop(10);
            }
            return in_a_millisecond(clock);
        case 1: {
            const auto heard = drain(a);
            if (!heard || !heard->empty()) {
                return stop(11);
            }
            if (!a.send(tagged(2)).value_or(false)) {
                return stop(12);
            }
            return in_a_millisecond(clock);
        }
        case 2: {
            auto listening = machine.udp(closed);
            if (!listening) {
                return stop(13);  // another program took the port meanwhile
            }
            b.emplace(std::move(*listening));
            if (!a.send(tagged(3)).value_or(false)) {
                return stop(14);
            }
            return in_a_millisecond(clock);
        }
        default: {
            if (!b) {
                return stop(16);
            }
            const auto heard = drain(*b);
            const std::vector<Heard> want{{3, a.local()}};
            return stop(heard && *heard == want ? 0 : 15);
        }
        }
    }
};

std::expected<void, Error> assemble_closed_peer(Machine& machine, Runner& runner, const NoConfig&) {
    const std::uint32_t own = testkit::local_address(machine);
    auto a = machine.udp(Endpoint{own, 0});
    Endpoint closed{};
    {
        auto gone = machine.udp(Endpoint{own, 0});
        if (!a || !gone) {
            return std::unexpected(Error{Error::Kind::invalid, Error::Operation::bind, 0});
        }
        closed = gone->local();
    }
    runner.emplace<ClosedPeer>(Placement::off_path, testkit::first_allowed_core(), machine,
                               machine.clock(), runner.program(), std::move(*a), closed);
    return {};
}

TEST(UdpContract, RefusalsFromAPeerThatIsNotListeningAreSilent) {
    EXPECT_EQ(testkit::run_program(assemble_closed_peer, NoConfig{}, {.perfect_network = true}), 0);
}

}  // namespace
}  // namespace darkstar::platform
