#include "darkstar/platform/EventLog.h"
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
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace darkstar::platform {
namespace {

constexpr std::int64_t ms = 1'000'000;
constexpr std::int64_t second = 1'000 * ms;

struct Seen {
    std::int64_t time;
    std::uint16_t machine, program, component;
    EventKind kind;
    std::uint32_t channel;
};

struct Recorder final : SeamObserver {
    std::vector<Seen> events;
    void on_event(const SeamEvent& e) override {
        events.push_back({e.time_ns, e.machine, e.program, e.component, e.kind, e.channel});
    }
    std::vector<Seen> of(EventKind kind) const {
        std::vector<Seen> out;
        std::copy_if(events.begin(), events.end(), std::back_inserter(out),
                     [&](const Seen& s) { return s.kind == kind; });
        return out;
    }
};

WorldConfig config(std::uint64_t seed, std::int64_t run_ns, SeamObserver* observer = nullptr) {
    return WorldConfig{seed, run_ns, observer, nullptr};
}

Ticks ticks(const Clock& clock, std::int64_t ns) {
    return static_cast<Ticks>(static_cast<unsigned __int128>(ns) * clock.ticks_per_second() /
                              1'000'000'000U);
}

// Asks to run again a period after each on-time step; records for every step whether it came
// before its time. Only on-time steps count toward the limit.
struct Waiter {
    Clock& clock;
    Program& program;
    std::vector<bool>* early;
    int limit;
    std::int64_t period_ns;
    Ticks requested = 0;
    int on_time = 0;
    StepResult step() {
        const Ticks now = clock.now();
        const bool before = requested != 0 && now < requested;
        early->push_back(before);
        if (!before) {
            if (++on_time == limit) {
                program.stop(0);
            }
            requested = now + ticks(clock, period_ns);
        }
        return {StepResult::Kind::wake_at, requested};
    }
};

struct WaiterConfig {
    std::vector<bool>* early;
    int limit;
    std::int64_t period_ns;
    int core;
};

std::expected<void, Error> assemble_waiter(Machine& m, Runner& r, const WaiterConfig& c) {
    r.emplace<Waiter>(Placement::off_path, c.core, m.clock(), r.program(), c.early, c.limit,
                      c.period_ns);
    return {};
}

TEST(Scheduler, NeverBeforeReadyTimeExceptEarlySteps) {
    int seeds_with_early = 0;
    for (std::uint64_t seed = 1; seed <= 50; ++seed) {
        Recorder recorder;
        World world(config(seed, 10 * second, &recorder));
        Machine& m = world.add_machine("m1");
        std::vector<bool> early;
        world.start(m, "p", assemble_waiter, WaiterConfig{&early, 2000, ms, 0});
        testkit::run_world(world);
        // Each step that came before its time must follow an early_step event for it.
        std::size_t step = 0;
        bool marked = false;
        for (const Seen& s : recorder.events) {
            if (s.kind == EventKind::early_step) {
                marked = true;
            } else if (s.kind == EventKind::step_start) {
                ASSERT_LT(step, early.size());
                EXPECT_TRUE(!early[step] || marked) << "seed " << seed << " step " << step;
                seeds_with_early += early[step] ? 1 : 0;
                marked = false;
                ++step;
            }
        }
        EXPECT_EQ(step, early.size());
    }
    EXPECT_GT(seeds_with_early, 0);
}

// Reads the clock and reports work, a fixed number of times.
struct Busy {
    Clock& clock;
    Program& program;
    int limit;
    int steps = 0;
    StepResult step() {
        (void)clock.now();
        if (++steps == limit) {
            program.stop(0);
            return {StepResult::Kind::idle, 0};
        }
        return {StepResult::Kind::worked, 0};
    }
};

struct BusyConfig {
    std::vector<int> cores;
    int limit;
};

std::expected<void, Error> assemble_busy(Machine& m, Runner& r, const BusyConfig& c) {
    for (const int core : c.cores) {
        r.emplace<Busy>(Placement::off_path, core, m.clock(), r.program(), c.limit);
    }
    return {};
}

TEST(Scheduler, OneCoreNeverOverlaps) {
    Recorder recorder;
    World world(config(testkit::seed(), 10 * second, &recorder));
    Machine& m = world.add_machine("m1");
    world.start(m, "p", assemble_busy, BusyConfig{{0, 0, 1}, 2000});
    testkit::run_world(world);
    // Components 0 and 1 share core 0; their step intervals must never overlap.
    std::vector<std::pair<std::int64_t, std::int64_t>> intervals;
    std::map<std::uint16_t, std::int64_t> open;
    for (const Seen& s : recorder.events) {
        if (s.component > 1) {
            continue;
        }
        if (s.kind == EventKind::step_start) {
            open[s.component] = s.time;
        } else if (s.kind == EventKind::step_end) {
            intervals.emplace_back(open[s.component], s.time);
        }
    }
    std::sort(intervals.begin(), intervals.end());
    ASSERT_GT(intervals.size(), 1000U);
    for (std::size_t i = 1; i < intervals.size(); ++i) {
        ASSERT_GE(intervals[i].first, intervals[i - 1].second) << "overlap at step " << i;
    }
}

TEST(Scheduler, TimeJumpsToTheNextEvent) {
    Recorder recorder;
    const std::uint64_t seed = testkit::seed();
    World world(config(seed, 100 * second, &recorder));
    Machine& m = world.add_machine("m1");
    std::vector<bool> early;
    world.start(m, "p", assemble_waiter, WaiterConfig{&early, 11, second, 0});
    const RunResult result = testkit::run_world(world);
    const auto steps = recorder.of(EventKind::step_start).size();
    const auto early_marks = recorder.of(EventKind::early_step).size();
    EXPECT_LE(steps - early_marks, 11U);
    // Ten periods of one second on the machine's own counter: a fast machine measures them short.
    const double rate = static_cast<double>(MachineClock(seed, 0).rate());
    const double ten_periods = 10e9 * static_cast<double>(MachineClock::nominal_ticks_per_second) / rate;
    EXPECT_GE(static_cast<double>(result.end_ns), ten_periods - 1e6);
    EXPECT_LE(static_cast<double>(result.end_ns), ten_periods + 1e8);
}

// Returns idle each step; stops after a few.
struct Idler {
    Clock& clock;
    Program& program;
    int steps = 0;
    StepResult step() {
        (void)clock.now();
        if (++steps == 6) {
            program.stop(0);
        }
        return {StepResult::Kind::idle, 0};
    }
};

struct PlacementConfig {
    Placement placement;
};

std::expected<void, Error> assemble_idler(Machine& m, Runner& r, const PlacementConfig& c) {
    r.emplace<Idler>(c.placement, 0, m.clock(), r.program());
    return {};
}

// The gaps between consecutive step starts, leaving out any that a freeze or early step touched.
std::vector<std::int64_t> clean_gaps(const Recorder& recorder) {
    std::vector<std::int64_t> gaps;
    const Seen* previous = nullptr;
    bool disturbed = false;
    for (const Seen& s : recorder.events) {
        if (s.kind == EventKind::freeze_start || s.kind == EventKind::early_step) {
            disturbed = true;
        }
        if (s.kind == EventKind::step_start) {
            if (previous != nullptr && !disturbed) {
                gaps.push_back(s.time - previous->time);
            }
            previous = &s;
            disturbed = false;
        }
    }
    return gaps;
}

TEST(Scheduler, IdleRetryTimes) {
    for (const auto [placement, expected] : {std::pair{Placement::off_path, 1'000 + ms},
                                             std::pair{Placement::hot, std::int64_t{100 + 10'000}}}) {
        Recorder recorder;
        World world(config(testkit::seed(), second, &recorder));
        Machine& m = world.add_machine("m1");
        world.start(m, "p", assemble_idler, PlacementConfig{placement});
        testkit::run_world(world);
        const auto gaps = clean_gaps(recorder);
        ASSERT_FALSE(gaps.empty());
        for (const std::int64_t gap : gaps) {
            EXPECT_EQ(gap, expected);
        }
    }
}

// Asks once for a counter value already past, then stops.
struct LateAsker {
    Clock& clock;
    Program& program;
    int steps = 0;
    StepResult step() {
        const Ticks now = clock.now();
        if (++steps == 2) {
            program.stop(0);
        }
        return {StepResult::Kind::wake_at, now - 1};
    }
};

std::expected<void, Error> assemble_late(Machine& m, Runner& r, const PlacementConfig&) {
    r.emplace<LateAsker>(Placement::off_path, 0, m.clock(), r.program());
    return {};
}

TEST(Scheduler, WakeAtPastIsReadyAtOnce) {
    Recorder recorder;
    World world(config(testkit::seed(), second, &recorder));
    Machine& m = world.add_machine("m1");
    world.start(m, "p", assemble_late, PlacementConfig{});
    testkit::run_world(world);
    const auto starts = recorder.of(EventKind::step_start);
    const auto ends = recorder.of(EventKind::step_end);
    ASSERT_GE(starts.size(), 2U);
    if (recorder.of(EventKind::freeze_start).empty()) {
        EXPECT_EQ(starts[1].time, ends[0].time);
    }
}

// Reports work without touching the seam: breaks the step contract.
struct Lazy {
    StepResult step() { return {StepResult::Kind::worked, 0}; }
};

std::expected<void, Error> assemble_lazy(Machine&, Runner& r, const PlacementConfig&) {
    r.emplace<Lazy>(Placement::off_path, 0);
    return {};
}

TEST(Scheduler, WorkedWithoutSeamCallFails) {
    World world(config(testkit::seed(), second));
    Machine& m = world.add_machine("m1");
    world.start(m, "p", assemble_lazy, PlacementConfig{});
    const RunResult result = testkit::run_world(world);
    EXPECT_FALSE(result.passed);
    ASSERT_EQ(result.failures.size(), 1U);
    EXPECT_NE(result.failures[0].find("step contract"), std::string::npos);
    EXPECT_NE(result.failures[0].find("m1/p/Lazy"), std::string::npos);
}

// A step that never returns.
struct Spinner {
    StepResult step() {
        volatile bool forever = true;
        while (forever) {
        }
        return {StepResult::Kind::idle, 0};
    }
};

std::expected<void, Error> assemble_spinner(Machine&, Runner& r, const PlacementConfig&) {
    r.emplace<Spinner>(Placement::off_path, 0);
    return {};
}

TEST(Scheduler, HungStepFailsTheRun) {
    GTEST_FLAG_SET(death_test_style, "threadsafe");
    EXPECT_EXIT(
        {
            World world(config(testkit::seed(), second));
            Machine& m = world.add_machine("m1");
            world.start(m, "p", assemble_spinner, PlacementConfig{});
            testkit::run_world(world);
        },
        testing::ExitedWithCode(3), "hung step: m1/p/Spinner");
}

// Adds components from inside its own step: enough of them that the world's table must grow.
struct Grower {
    Clock& clock;
    Runner& runner;
    StepResult step() {
        (void)clock.now();
        for (int i = 0; i < 64; ++i) {
            runner.emplace<Grower>(Placement::off_path, 0, clock, runner);
        }
        return {StepResult::Kind::worked, 0};
    }
};

std::expected<void, Error> assemble_grower(Machine& m, Runner& r, const PlacementConfig&) {
    r.emplace<Grower>(Placement::off_path, 0, m.clock(), r);
    return {};
}

// Programs are assembled before the run; a component added by a step would move the table the
// running step still points into.
TEST(Scheduler, AddingAComponentDuringAStepIsABug) {
    GTEST_FLAG_SET(death_test_style, "threadsafe");
    EXPECT_DEATH(
        {
            World world(config(testkit::seed(), second));
            Machine& m = world.add_machine("m1");
            world.start(m, "p", assemble_grower, PlacementConfig{});
            world.run();
        },
        "during a step");
}

std::expected<void, Error> assemble_two_hot(Machine& m, Runner& r, const PlacementConfig&) {
    r.emplace<Idler>(Placement::hot, 0, m.clock(), r.program());
    r.emplace<Idler>(Placement::hot, 0, m.clock(), r.program());
    return {};
}

// A hot core belongs to one thread in production; the simulation refuses the setup too.
TEST(Scheduler, SharedHotCoreFailsTheRun) {
    World world(config(testkit::seed(), second));
    Machine& m = world.add_machine("m1");
    world.start(m, "p", assemble_two_hot, PlacementConfig{});
    const RunResult result = testkit::run_world(world);
    EXPECT_FALSE(result.passed);
    ASSERT_FALSE(result.failures.empty());
    EXPECT_NE(result.failures[0].find("hot core"), std::string::npos) << result.failures[0];
}

TEST(Scheduler, FrozenCoreRunsNothing) {
    Recorder recorder;
    World world(config(testkit::seed(), 10 * second, &recorder));
    Machine& m = world.add_machine("m1");
    world.start(m, "p", assemble_busy, BusyConfig{{0}, 200'000});
    testkit::run_world(world);
    const auto starts = recorder.of(EventKind::freeze_start);
    const auto ends = recorder.of(EventKind::freeze_end);
    ASSERT_FALSE(starts.empty());
    ASSERT_EQ(starts.size(), ends.size());
    for (const Seen& step : recorder.of(EventKind::step_start)) {
        for (std::size_t i = 0; i < starts.size(); ++i) {
            ASSERT_FALSE(step.time >= starts[i].time && step.time < ends[i].time)
                << "a step started at " << step.time << " inside a freeze";
        }
    }
}

TEST(Scheduler, ObserverSeesTimeOrder) {
    Recorder recorder;
    World world(config(testkit::seed(), 10 * second, &recorder));
    std::array<std::vector<bool>, 2> early{};
    int machine = 0;
    for (const char* name : {"m1", "m2"}) {
        Machine& m = world.add_machine(name);
        world.start(m, "busy", assemble_busy, BusyConfig{{0, 1}, 5000});
        world.start(m, "wait", assemble_waiter,
                    WaiterConfig{&early[static_cast<std::size_t>(machine++)], 500, 3 * ms, 1});
    }
    testkit::run_world(world);
    ASSERT_GT(recorder.events.size(), 10'000U);
    for (std::size_t i = 1; i < recorder.events.size(); ++i) {
        ASSERT_LE(recorder.events[i - 1].time, recorder.events[i].time) << "at event " << i;
    }
}

TEST(Scheduler, TiesBrokenBySeed) {
    std::set<std::uint16_t> first_programs;
    for (std::uint64_t seed = 1; seed <= 20; ++seed) {
        Recorder recorder;
        World world(config(seed, ms, &recorder));
        Machine& m = world.add_machine("m1");
        world.start(m, "a", assemble_busy, BusyConfig{{0}, 3});
        world.start(m, "b", assemble_busy, BusyConfig{{1}, 3});
        testkit::run_world(world);
        first_programs.insert(recorder.of(EventKind::step_start).front().program);
    }
    EXPECT_EQ(first_programs.size(), 2U);
}

std::uint64_t log_hash(std::uint64_t seed) {
    World world(config(seed, 10 * second));
    Machine& m1 = world.add_machine("m1");
    Machine& m2 = world.add_machine("m2");
    world.start(m1, "busy", assemble_busy, BusyConfig{{0, 1}, 3000});
    std::vector<bool> early;
    world.start(m2, "wait", assemble_waiter, WaiterConfig{&early, 300, 2 * ms, 0});
    testkit::run_world(world);
    return world.events().hash();
}

TEST(Scheduler, SameSeedSameLog) {
    EXPECT_EQ(log_hash(42), log_hash(42));
    EXPECT_NE(log_hash(42), log_hash(43));
}

// Stops its program with a code after a few steps.
struct Quitter {
    Clock& clock;
    Program& program;
    int code;
    int steps = 0;
    StepResult step() {
        (void)clock.now();
        if (++steps == 3) {
            program.stop(code);
        }
        return {StepResult::Kind::idle, 0};
    }
};

struct QuitConfig {
    int code;
};

std::expected<void, Error> assemble_quitter(Machine& m, Runner& r, const QuitConfig& c) {
    r.emplace<Quitter>(Placement::off_path, 0, m.clock(), r.program(), c.code);
    return {};
}

TEST(Scheduler, StopEndsOnlyThatProgram) {
    Recorder recorder;
    World world(config(testkit::seed(), 100 * ms, &recorder));
    Machine& m = world.add_machine("m1");
    world.start(m, "a", assemble_quitter, QuitConfig{5});
    world.start(m, "b", assemble_busy, BusyConfig{{1}, 1'000'000});
    const RunResult result = testkit::run_world(world);
    ASSERT_EQ(result.exits.size(), 2U);
    EXPECT_EQ(result.exits[0].program, "a");
    EXPECT_EQ(result.exits[0].code, 5);
    EXPECT_EQ(result.exits[1].program, "b");
    EXPECT_EQ(result.exits[1].code, -1);
    const auto stop = recorder.of(EventKind::program_stop).front().time;
    const auto later = std::count_if(recorder.events.begin(), recorder.events.end(), [&](const Seen& s) {
        return s.kind == EventKind::step_start && s.program == 1 && s.time > stop;
    });
    EXPECT_GT(later, 0);
}

TEST(Scheduler, FreezesFallBetweenSteps) {
    Recorder recorder;
    World world(config(testkit::seed(), 10 * second, &recorder));
    Machine& m = world.add_machine("m1");
    world.start(m, "p", assemble_busy, BusyConfig{{0}, 200'000});
    testkit::run_world(world);
    std::vector<std::pair<std::int64_t, std::int64_t>> steps;
    std::vector<std::int64_t> freezes;
    std::int64_t open = 0;
    for (const Seen& s : recorder.events) {
        if (s.kind == EventKind::step_start) {
            open = s.time;
        } else if (s.kind == EventKind::step_end) {
            steps.emplace_back(open, s.time);
        } else if (s.kind == EventKind::freeze_start) {
            freezes.push_back(s.time);
        }
    }
    ASSERT_FALSE(freezes.empty());
    for (const std::int64_t f : freezes) {
        // The last step that started before the freeze must have ended by then.
        auto after = std::upper_bound(steps.begin(), steps.end(), std::pair{f, std::int64_t{0}});
        if (after != steps.begin()) {
            const auto& before = *std::prev(after);
            ASSERT_LE(before.second, f) << "a freeze began inside a step at " << f;
        }
    }
}

// Stops its program twice; the first code must stand.
struct DoubleStop {
    Clock& clock;
    Program& program;
    StepResult step() {
        (void)clock.now();
        program.stop(5);
        program.stop(9);
        return {StepResult::Kind::idle, 0};
    }
};

std::expected<void, Error> assemble_double_stop(Machine& m, Runner& r, const PlacementConfig&) {
    r.emplace<DoubleStop>(Placement::off_path, 0, m.clock(), r.program());
    return {};
}

TEST(Scheduler, FirstStopWins) {
    World world(config(testkit::seed(), second));
    Machine& m = world.add_machine("m1");
    world.start(m, "p", assemble_double_stop, PlacementConfig{});
    EXPECT_EQ(testkit::run_world(world).exits[0].code, 5);
}

// Reads the clock and flushes its file from its destructor, after the run has ended.
struct FlushOnExit {
    Clock& clock;
    Program& program;
    File file;
    ~FlushOnExit() {
        (void)clock.now();
        (void)file.append(std::array<std::byte, 8>{});
        file.start_flush();
    }
    StepResult step() {
        (void)clock.now();
        program.stop(0);
        return {StepResult::Kind::idle, 0};
    }
};

std::expected<void, Error> assemble_flush_on_exit(Machine& m, Runner& r, const PlacementConfig&) {
    auto file = m.open_file("exit", false);
    if (!file) {
        return std::unexpected(file.error());
    }
    r.emplace<FlushOnExit>(Placement::off_path, 0, m.clock(), r.program(), std::move(*file));
    return {};
}

// The sanitizers fail this test if a destructor's seam call touches what the world already freed.
TEST(Scheduler, ComponentDestructorMayUseTheSeam) {
    {
        World world(config(testkit::seed(), second));
        Machine& m = world.add_machine("m1");
        world.start(m, "p", assemble_flush_on_exit, PlacementConfig{});
        EXPECT_EQ(testkit::run_world(world).exits[0].code, 0);
    }
    SUCCEED();
}

struct Collector final : EventSink {
    std::vector<EventRecord> records;
    void write(std::span<const EventRecord> batch) override {
        records.insert(records.end(), batch.begin(), batch.end());
    }
};

TEST(Scheduler, SinkGetsTheWholeLog) {
    Collector sink;
    WorldConfig c = config(testkit::seed(), second);
    c.sink = &sink;
    c.ring_records = 16;
    World world(c);
    Machine& m = world.add_machine("m1");
    world.start(m, "p", assemble_busy, BusyConfig{{0}, 500});
    testkit::run_world(world);
    ASSERT_GT(world.events().count(), 16U);
    ASSERT_EQ(sink.records.size(), world.events().count());
    std::uint64_t hash = EventLog::initial_hash;
    for (const EventRecord& r : sink.records) {
        hash = EventLog::fold(hash, r);
    }
    EXPECT_EQ(hash, world.events().hash());
}

// Reads the clock, sends one datagram, reads the clock again, then stops its program.
struct ReadSendRead {
    Clock& clock;
    Program& program;
    UdpSocket socket;
    StepResult step() {
        (void)clock.now();
        const std::array<std::byte, 8> bytes{};
        (void)socket.send(Endpoint{socket.local().address, 1}, bytes);
        (void)clock.now();
        program.stop(0);
        return {StepResult::Kind::idle, 0};
    }
};

std::expected<void, Error> assemble_read_send_read(Machine& m, Runner& r, const PlacementConfig&) {
    auto socket = m.udp(Endpoint{0, 0});
    if (!socket) {
        return std::unexpected(socket.error());
    }
    r.emplace<ReadSendRead>(Placement::off_path, 0, m.clock(), r.program(), std::move(*socket));
    return {};
}

// Two machines step at the same instant, one after the other. Their second clock readings fall at
// the same later time, and must reach the log in the order the steps ran, not in any other.
TEST(Scheduler, EqualTimesKeepTheOrderEventsHappened) {
    for (std::uint64_t seed = 1; seed <= 10; ++seed) {
        Recorder recorder;
        World world(config(seed, second, &recorder));
        Machine& a = world.add_machine("a");
        Machine& b = world.add_machine("b");
        world.start(a, "p", assemble_read_send_read, PlacementConfig{});
        world.start(b, "p", assemble_read_send_read, PlacementConfig{});
        testkit::run_world(world);
        const auto starts = recorder.of(EventKind::step_start);
        const auto readings = recorder.of(EventKind::counter_reading);
        ASSERT_EQ(starts.size(), 2U);
        ASSERT_EQ(readings.size(), 4U);
        ASSERT_EQ(starts[0].time, starts[1].time) << "seed " << seed;
        ASSERT_EQ(readings[2].time, readings[3].time) << "seed " << seed;
        EXPECT_EQ(readings[2].machine, starts[0].machine) << "seed " << seed;
        EXPECT_EQ(readings[3].machine, starts[1].machine) << "seed " << seed;
    }
}

// Stops another program, then its own.
struct Boss {
    Clock& clock;
    Program& own;
    Program*& worker;
    StepResult step() {
        (void)clock.now();
        worker->stop(0);
        own.stop(0);
        return {StepResult::Kind::idle, 0};
    }
};

struct BossConfig {
    Program** worker;
};

std::expected<void, Error> assemble_worker(Machine& m, Runner& r, const BossConfig& c) {
    *c.worker = &r.program();
    r.emplace<Idler>(Placement::off_path, 1, m.clock(), r.program());
    return {};
}

std::expected<void, Error> assemble_boss(Machine& m, Runner& r, const BossConfig& c) {
    r.emplace<Boss>(Placement::off_path, 0, m.clock(), r.program(), *c.worker);
    return {};
}

// A stop recorded under the stopped program names no component of it when the stop came from
// another program; it named the stopping component's index, which belongs to a different program.
TEST(Scheduler, StopFromAnotherProgramNamesNoComponent) {
    Recorder recorder;
    World world(config(testkit::seed(), second, &recorder));
    Machine& m = world.add_machine("m1");
    Program* worker = nullptr;
    world.start(m, "worker", assemble_worker, BossConfig{&worker});
    world.start(m, "boss", assemble_boss, BossConfig{&worker});
    testkit::run_world(world);
    const auto stops = recorder.of(EventKind::program_stop);
    ASSERT_EQ(stops.size(), 2U);
    EXPECT_EQ(stops[0].program, 0U);  // the worker, stopped by the boss
    EXPECT_EQ(stops[0].component, no_component);
    EXPECT_EQ(stops[1].program, 1U);  // the boss, by its own component 0
    EXPECT_EQ(stops[1].component, 0U);
}

struct StepFailure {};

// Throws from its step.
struct Thrower {
    Clock& clock;
    StepResult step() {
        (void)clock.now();
        throw StepFailure{};
    }
};

std::expected<void, Error> assemble_thrower(Machine& m, Runner& r, const PlacementConfig&) {
    r.emplace<Thrower>(Placement::off_path, 0, m.clock());
    return {};
}

// An exception out of the run reaches run_world's caller, instead of ending the process because
// the watchdog thread was still running.
TEST(Scheduler, ExceptionReachesTheCaller) {
    World world(config(testkit::seed(), second));
    Machine& m = world.add_machine("m1");
    world.start(m, "p", assemble_thrower, PlacementConfig{});
    EXPECT_THROW(testkit::run_world(world), StepFailure);
}

}  // namespace
}  // namespace darkstar::platform
