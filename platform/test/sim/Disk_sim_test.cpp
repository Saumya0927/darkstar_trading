#include "darkstar/platform/Machine.h"
#include "darkstar/platform/Runner.h"
#include "darkstar/platform/SeamObserver.h"
#include "darkstar/platform/World.h"
#include "darkstar/testkit/RunWorld.h"
#include "darkstar/testkit/Seed.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstring>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace darkstar::platform {
namespace {

constexpr std::int64_t second = 1'000'000'000;
constexpr std::uint64_t gib = 1ULL << 30;

struct Recorder final : SeamObserver {
    std::vector<std::pair<std::int64_t, EventKind>> events;
    std::vector<std::uint64_t> covered;  // each completed flush's length, in completion order
    void on_event(const SeamEvent& e) override {
        events.emplace_back(e.time_ns, e.kind);
        if (e.kind == EventKind::flush_done && e.bytes.size() == sizeof(std::uint64_t)) {
            std::uint64_t length = 0;
            std::memcpy(&length, e.bytes.data(), sizeof length);
            covered.push_back(length);
        }
    }
};

std::vector<std::byte> bytes(std::size_t n, std::uint8_t first) {
    std::vector<std::byte> out(n);
    for (std::size_t i = 0; i < n; ++i) {
        out[i] = static_cast<std::byte>(static_cast<std::uint8_t>(first + i));
    }
    return out;
}

// Appends a record, flushes, and waits for durability, `count` times.
struct Flusher {
    Clock& clock;
    Program& program;
    File file;
    int count;
    int done = 0;
    bool waiting = false;
    StepResult step() {
        (void)clock.now();
        if (!waiting) {
            (void)file.append(bytes(64, 0));
            file.start_flush();
            waiting = true;
        } else if (file.durable().value_or(0) == file.appended()) {
            waiting = false;
            if (++done == count) {
                program.stop(0);
            }
        }
        return {StepResult::Kind::idle, 0};
    }
};

struct FlushConfig {
    int count;
};

std::expected<void, Error> assemble_flusher(Machine& m, Runner& r, const FlushConfig& c) {
    auto file = m.open_file("journal", false);
    if (!file) {
        return std::unexpected(file.error());
    }
    r.emplace<Flusher>(Placement::off_path, 0, m.clock(), r.program(), std::move(*file), c.count);
    return {};
}

TEST(Disk, FlushTimesFollowTheTable) {
    Recorder recorder;
    World world(WorldConfig{testkit::seed(), 100 * second, &recorder, nullptr});
    Machine& m = world.add_machine("m1");
    world.start(m, "p", assemble_flusher, FlushConfig{10'000});
    const RunResult result = testkit::run_world(world);
    ASSERT_EQ(result.exits[0].code, 0);
    std::vector<std::int64_t> times;
    std::int64_t started = 0;
    for (const auto& [time, kind] : recorder.events) {
        if (kind == EventKind::flush_start) {
            started = time;
        } else if (kind == EventKind::flush_done) {
            times.push_back(time - started);
        }
    }
    ASSERT_EQ(times.size(), 10'000U);
    std::sort(times.begin(), times.end());
    EXPECT_GE(times[5'000], 2'000'000);
    EXPECT_LE(times[5'000], 2'200'000);
    // The p99 sits on a knee of the table and scatters by seed, hence the loose bounds.
    EXPECT_GE(times[9'900], 3'000'000);
    EXPECT_LE(times[9'900], 4'000'000);
}

// Stops with the code of the first check that fails, or 0 once all pass.
struct DurabilityRules {
    Machine& machine;
    Program& program;
    std::optional<File> file{};
    int phase = 0;
    std::uint64_t free_before = 0;
    StepResult step() {
        switch (phase) {
        case 0: {
            file = *machine.open_file("rules", false);
            free_before = *machine.free_disk_bytes("rules");
            (void)file.value().append(bytes(100, 0));
            file.value().start_flush();
            (void)file.value().append(bytes(50, 100));  // too late for the flush already started
            if (*machine.free_disk_bytes("rules") != free_before - 150) {
                program.stop(10);
            }
            phase = 1;
            break;
        }
        case 1:
            if (!file.has_value()) {
                program.stop(12);
            } else if (file->durable().value_or(0) > 100) {
                program.stop(11);  // a flush covered bytes appended after it started
            } else if (file->durable().value_or(0) == 100) {
                file->start_flush();
                file->start_flush();  // two overlapping flushes
                phase = 2;
            }
            break;
        case 2:
            if (!file.has_value()) {
                program.stop(12);
            } else if (file->durable().value_or(0) == 150) {
                program.stop(0);
            }
            break;
        default:
            break;
        }
        return {StepResult::Kind::idle, 0};
    }
};

struct NoConfig {};

std::expected<void, Error> assemble_rules(Machine& m, Runner& r, const NoConfig&) {
    r.emplace<DurabilityRules>(Placement::off_path, 0, m, r.program());
    return {};
}

TEST(Disk, DurableNeverCoversLaterAppendsAndFreeSpaceShrinks) {
    World world(WorldConfig{testkit::seed(), 10 * second, nullptr, nullptr});
    Machine& m = world.add_machine("m1");
    world.start(m, "p", assemble_rules, NoConfig{});
    const RunResult result = testkit::run_world(world);
    EXPECT_EQ(result.exits[0].code, 0);
}

// Starts three flushes at once, covering 10, 20 and 30 bytes, then waits for the last.
struct ThreeFlushes {
    Program& program;
    File file;
    bool started = false;
    StepResult step() {
        if (!started) {
            for (int i = 0; i < 3; ++i) {
                (void)file.append(bytes(10, 0));
                file.start_flush();
            }
            started = true;
        } else if (file.durable().value_or(0) == 30) {
            program.stop(0);
        }
        return {StepResult::Kind::idle, 0};
    }
};

std::expected<void, Error> assemble_three(Machine& m, Runner& r, const NoConfig&) {
    auto file = m.open_file("three", false);
    if (!file) {
        return std::unexpected(file.error());
    }
    r.emplace<ThreeFlushes>(Placement::off_path, 0, r.program(), std::move(*file));
    return {};
}

TEST(Disk, FlushesCompleteInOrder) {
    for (std::uint64_t seed = 1; seed <= 20; ++seed) {
        Recorder recorder;
        World world(WorldConfig{seed, 10 * second, &recorder, nullptr});
        Machine& m = world.add_machine("m1");
        world.start(m, "p", assemble_three, NoConfig{});
        testkit::run_world(world);
        EXPECT_EQ(recorder.covered, (std::vector<std::uint64_t>{10, 20, 30})) << "seed " << seed;
    }
}

TEST(Disk, CapacityInRange) {
    for (std::uint64_t seed = 0; seed < 1000; ++seed) {
        World world(WorldConfig{seed, second, nullptr, nullptr});
        Machine& m = world.add_machine("m1");
        const auto free = m.free_disk_bytes("anything");
        ASSERT_TRUE(free);
        ASSERT_GE(*free, 64 * gib);
        ASSERT_LE(*free, 512 * gib);
    }
}

// Appends a known record and stops.
struct Writer {
    Program& program;
    File file;
    StepResult step() {
        (void)file.append(bytes(10, 7));
        program.stop(0);
        return {StepResult::Kind::idle, 0};
    }
};

std::expected<void, Error> assemble_writer(Machine& m, Runner& r, const NoConfig&) {
    auto file = m.open_file("out.bin", true);
    if (!file) {
        return std::unexpected(file.error());
    }
    r.emplace<Writer>(Placement::off_path, 0, r.program(), std::move(*file));
    return {};
}

TEST(Disk, WorldFileShowsTheBytes) {
    World world(WorldConfig{testkit::seed(), second, nullptr, nullptr});
    Machine& m = world.add_machine("m1");
    world.start(m, "p", assemble_writer, NoConfig{});
    testkit::run_world(world);
    const auto shown = world.file(m, "out.bin");
    EXPECT_EQ(std::vector<std::byte>(shown.begin(), shown.end()), bytes(10, 7));
    EXPECT_TRUE(world.file(m, "missing").empty());
}

// How long m1's first flush takes, with or without m2 flushing alongside.
std::int64_t first_flush_of_m1(std::uint64_t seed, bool other_machine_flushes) {
    struct Times final : SeamObserver {
        std::int64_t start = -1;
        std::int64_t length = -1;
        void on_event(const SeamEvent& e) override {
            if (e.machine != 0 || length >= 0) {
                return;
            }
            if (e.kind == EventKind::flush_start) {
                start = e.time_ns;
            } else if (e.kind == EventKind::flush_done) {
                length = e.time_ns - start;
            }
        }
    } times;
    World world(WorldConfig{seed, second, &times, nullptr});
    Machine& m1 = world.add_machine("m1");
    Machine& m2 = world.add_machine("m2");
    if (other_machine_flushes) {
        world.start(m2, "p", assemble_flusher, FlushConfig{3});
    }
    world.start(m1, "p", assemble_flusher, FlushConfig{1});
    testkit::run_world(world);
    return times.length;
}

// Shrinking a failing run removes faults, which must not move any other flush's random draw.
TEST(Disk, FlushTimesAreKeyedPerFile) {
    for (std::uint64_t seed = 1; seed <= 10; ++seed) {
        EXPECT_EQ(first_flush_of_m1(seed, false), first_flush_of_m1(seed, true)) << "seed " << seed;
    }
}

struct Truncator {
    Machine& machine;
    Program& program;
    StepResult step() {
        const auto before = machine.free_disk_bytes("t").value_or(0);
        {
            auto file = machine.open_file("t", false);
            if (!file || !file->append(bytes(100, 0))) {
                program.stop(10);
                return {StepResult::Kind::idle, 0};
            }
        }
        const auto again = machine.open_file("t", true);
        program.stop(again && machine.free_disk_bytes("t").value_or(0) == before ? 0 : 11);
        return {StepResult::Kind::idle, 0};
    }
};

std::expected<void, Error> assemble_truncator(Machine& m, Runner& r, const NoConfig&) {
    r.emplace<Truncator>(Placement::off_path, 0, m, r.program());
    return {};
}

TEST(Disk, TruncateFreesTheSpace) {
    World world(WorldConfig{testkit::seed(), second, nullptr, nullptr});
    Machine& m = world.add_machine("m1");
    world.start(m, "p", assemble_truncator, NoConfig{});
    EXPECT_EQ(testkit::run_world(world).exits[0].code, 0);
}

std::expected<void, Error> assemble_early_append(Machine& m, Runner& r, const NoConfig&) {
    auto file = m.open_file("early", false);
    if (!file || !file->append(bytes(5, 1))) {
        return std::unexpected(Error{Error::Kind::io, Error::Operation::append, 0});
    }
    r.emplace<Writer>(Placement::off_path, 0, r.program(), std::move(*file));
    return {};
}

TEST(Disk, AppendOutsideAStepIsLogged) {
    struct Appends final : SeamObserver {
        int count = 0;
        void on_event(const SeamEvent& e) override { count += e.kind == EventKind::append ? 1 : 0; }
    } appends;
    World world(WorldConfig{testkit::seed(), second, &appends, nullptr});
    Machine& m = world.add_machine("m1");
    world.start(m, "p", assemble_early_append, NoConfig{});
    testkit::run_world(world);
    EXPECT_EQ(appends.count, 2);  // the one from assemble and the Writer's
}

// Appends 600 bytes twice and then 1 byte to a disk of 1,000 bytes, recording each result.
struct Filler {
    Clock& clock;
    Program& program;
    File file;
    std::vector<bool>& results;
    StepResult step() {
        (void)clock.now();
        const std::vector<std::byte> big(600);
        const std::vector<std::byte> one(1);
        results.push_back(file.append(big).has_value());
        results.push_back(file.append(big).has_value());
        results.push_back(file.append(one).has_value());
        program.stop(0);
        return {StepResult::Kind::idle, 0};
    }
};

struct FillConfig {
    std::vector<bool>* results;
};

std::expected<void, Error> assemble_filler(Machine& m, Runner& r, const FillConfig& c) {
    auto file = m.open_file("journal", true);
    if (!file) {
        return std::unexpected(file.error());
    }
    r.emplace<Filler>(Placement::off_path, 0, m.clock(), r.program(), std::move(*file), *c.results);
    return {};
}

// The 1 byte append would fit, but a file that failed once fails every later append.
TEST(Disk, FullDiskFailsAppendsFromThenOn) {
    std::vector<bool> results;
    WorldConfig config{testkit::seed(), second, nullptr, nullptr};
    config.disk_bytes = 1000;
    World world(config);
    Machine& m = world.add_machine("m1");
    world.start(m, "p", assemble_filler, FillConfig{&results});
    EXPECT_TRUE(testkit::run_world(world).passed);
    EXPECT_EQ(results, (std::vector<bool>{true, false, false}));
}

struct Input {
    std::uint64_t size = 0;
    std::vector<std::byte> bytes;
    std::uint64_t free = 0;
    bool operator==(const Input&) const = default;
};

struct InputConfig {
    Input* seen;
};

// Reads the whole input while the program is assembled, then stops at its first step
std::expected<void, Error> assemble_input(Machine& m, Runner& r, const InputConfig& c) {
    auto input = m.open_input("day");
    if (!input) {
        return std::unexpected(input.error());
    }
    c.seen->size = input->size();
    c.seen->bytes.resize(1'000);
    c.seen->bytes.resize(input->read(0, c.seen->bytes).value_or(0));
    c.seen->free = m.free_disk_bytes("day").value_or(0);
    struct Stop {
        Program& program;
        StepResult step() {
            program.stop(0);
            return {StepResult::Kind::idle, 0};
        }
    };
    r.emplace<Stop>(Placement::off_path, 0, r.program());
    return {};
}

TEST(Disk, PutFileIsThereWhenTheRunStarts) {
    WorldConfig config{testkit::seed(), second, nullptr, nullptr};
    config.disk_bytes = 1'000;
    World world(config);
    Machine& m = world.add_machine("m1");
    Machine& other = world.add_machine("m2");
    world.put_file(m, "day", bytes(900, 1));
    world.put_file(m, "day", bytes(300, 7));
    Input seen;
    world.start(m, "p", assemble_input, InputConfig{&seen});
    EXPECT_TRUE(testkit::run_world(world).passed);
    EXPECT_EQ(seen, (Input{300, bytes(300, 7), 700}));
    EXPECT_EQ(world.file(m, "day"), bytes(300, 7));
    EXPECT_TRUE(world.file(other, "day").empty());
}

TEST(DiskDeathTest, PutFileLargerThanTheDiskIsABug) {
    WorldConfig config{testkit::seed(), second, nullptr, nullptr};
    config.disk_bytes = 1'000;
    World world(config);
    Machine& m = world.add_machine("m1");
    EXPECT_DEATH(world.put_file(m, "day", bytes(1'001, 0)), "capacity");
}

TEST(DiskDeathTest, PutFileOnceTheRunStartedIsABug) {
    World world(WorldConfig{testkit::seed(), second, nullptr, nullptr});
    Machine& m = world.add_machine("m1");
    testkit::run_world(world);
    EXPECT_DEATH(world.put_file(m, "day", {}), "before the run");
}

}  // namespace
}  // namespace darkstar::platform
