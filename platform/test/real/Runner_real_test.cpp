#include "darkstar/platform/Machine.h"
#include "darkstar/platform/Runner.h"
#include "darkstar/testkit/Cores.h"
#include "darkstar/testkit/ScratchDir.h"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <fcntl.h>
#include <fstream>
#include <sched.h>
#include <spawn.h>
#include <sstream>
#include <string>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <vector>

extern char** environ;

namespace darkstar::platform {
namespace {

using std::chrono::milliseconds;
using std::chrono::steady_clock;

Ticks ms_to_ticks(const Clock& clock, std::uint64_t ms) { return clock.ticks_per_second() * ms / 1000; }

// Requests wake_at 2 ms ahead, 200 times; counts steps that came before their requested time.
struct Punctual {
    Clock& clock;
    Program& program;
    std::atomic<int>& early;
    Ticks requested = 0;
    int steps = 0;
    StepResult step() {
        const Ticks now = clock.now();
        if (requested != 0 && now < requested) {
            early.fetch_add(1);
        }
        if (++steps == 200) {
            program.stop(0);
        }
        requested = now + ms_to_ticks(clock, 2);
        return {StepResult::Kind::wake_at, requested};
    }
};

TEST(RealRunner, NeverStepsBeforeWakeAt) {
    Machine machine{CorePlan{}};
    Runner runner{machine};
    std::atomic<int> early{0};
    runner.emplace<Punctual>(Placement::off_path, testkit::first_allowed_core(), machine.clock(),
                             runner.program(), early);
    EXPECT_EQ(runner.run(), 0);
    EXPECT_EQ(early.load(), 0);
}

// Sleeps until 10 s from now unless data arrives on its registered socket.
struct Listener {
    Clock& clock;
    Program& program;
    UdpSocket socket;
    std::atomic<Ticks>& arrived;
    std::array<std::byte, 2048> storage{};
    StepResult step() {
        std::array<Datagram, 1> slots{Datagram{storage, 0, 0, {}}};
        auto got = socket.receive_batch(slots);
        if (got && *got > 0) {
            arrived.store(clock.now());
            program.stop(0);
            return {StepResult::Kind::idle, 0};
        }
        return {StepResult::Kind::wake_at, clock.now() + ms_to_ticks(clock, 10'000)};
    }
};

TEST(RealRunner, RegisteredDataWakesASleeper) {
    Machine machine{CorePlan{}};
    Runner runner{machine};
    auto socket = machine.udp(Endpoint{0x7F000001, 0});
    ASSERT_TRUE(socket);
    const Endpoint target = socket->local();
    const WakeId id = socket->wake_id();
    std::atomic<Ticks> arrived{0};
    auto& listener = runner.emplace<Listener>(Placement::off_path, testkit::first_allowed_core(),
                                              machine.clock(), runner.program(),
                                              std::move(*socket), arrived);
    runner.wake_on(listener, id);
    std::atomic<Ticks> sent{0};
    std::thread sender([&] {
        std::this_thread::sleep_for(milliseconds(100));
        auto out = machine.udp(Endpoint{0x7F000001, 0});
        const std::array<std::byte, 4> payload{};
        sent.store(machine.clock().now());
        if (!out || !out->send(target, payload)) {
            ADD_FAILURE() << "the sender could not send";
        }
    });
    EXPECT_EQ(runner.run(), 0);
    sender.join();
    // Woken by the data, not its 10 s wake time; how soon depends on the machine's load.
    EXPECT_LT(arrived.load() - sent.load(), ms_to_ticks(machine.clock(), 5'000));
}

// Sleeps until far in the future, counting its steps.
struct FarSleeper {
    Clock& clock;
    std::atomic<int>& steps;
    Ticks wake;
    StepResult step() {
        steps.fetch_add(1);
        return {StepResult::Kind::wake_at, wake};
    }
};

// Stops the program with each code in turn once its delay has passed.
struct Stopper {
    Clock& clock;
    Program& program;
    Ticks at;
    std::vector<int> codes;
    StepResult step() {
        if (clock.now() < at) {
            return {StepResult::Kind::wake_at, at};
        }
        for (const int code : codes) {
            program.stop(code);
        }
        return {StepResult::Kind::idle, 0};
    }
};

TEST(RealRunner, StopWakesAFarSleeper) {
    Machine machine{CorePlan{}};
    Runner runner{machine};
    std::atomic<int> steps{0};
    const int core = testkit::first_allowed_core();
    const Ticks now = machine.clock().now();
    runner.emplace<FarSleeper>(Placement::off_path, core, machine.clock(), steps,
                               now + ms_to_ticks(machine.clock(), 100'000));
    runner.emplace<Stopper>(Placement::off_path, core, machine.clock(), runner.program(),
                            now + ms_to_ticks(machine.clock(), 50), std::vector<int>{7});
    const auto start = steady_clock::now();
    EXPECT_EQ(runner.run(), 7);
    // Woken by the stop, not its 100 s wake time.
    EXPECT_LT(steady_clock::now() - start, milliseconds(10'000));
}

TEST(RealRunner, FirstStopWins) {
    Machine machine{CorePlan{}};
    Runner runner{machine};
    runner.emplace<Stopper>(Placement::off_path, testkit::first_allowed_core(), machine.clock(),
                            runner.program(), Ticks{0}, std::vector<int>{7, 9});
    EXPECT_EQ(runner.run(), 7);
}

// Records the core of every step.
struct CoreWatcher {
    Program& program;
    std::vector<int>& cores;
    StepResult step() {
        cores.push_back(sched_getcpu());
        if (cores.size() == 1000) {
            program.stop(0);
        }
        return {StepResult::Kind::worked, 0};
    }
};

TEST(RealRunner, HotThreadRunsOnItsCore) {
    Machine machine{CorePlan{}};
    Runner runner{machine};
    std::vector<int> cores;
    // A core other than the test thread's own, so the thread can only be there by being pinned.
    const int core = testkit::other_allowed_core(sched_getcpu());
    if (core < 0) {
        GTEST_SKIP() << "this process may run on one CPU only";
    }
    runner.emplace<CoreWatcher>(Placement::hot, core, runner.program(), cores);
    EXPECT_EQ(runner.run(), 0);
    ASSERT_EQ(cores.size(), 1000U);
    for (const int seen : cores) {
        ASSERT_EQ(seen, core);
    }
}

TEST(RealRunner, PinFailureReturnsOne) {
    Machine machine{CorePlan{}};
    Runner runner{machine};
    std::atomic<int> steps{0};
    runner.emplace<FarSleeper>(Placement::off_path, 4096, machine.clock(), steps, Ticks{0});
    testing::internal::CaptureStderr();
    EXPECT_EQ(runner.run(), 1);
    EXPECT_NE(testing::internal::GetCapturedStderr().find("4096"), std::string::npos);
    EXPECT_EQ(steps.load(), 0);
}

// Asks for a time already past once, then records how soon it was stepped again.
struct LateAsker {
    Clock& clock;
    Program& program;
    std::atomic<Ticks>& gap;
    Ticks asked_at = 0;
    StepResult step() {
        const Ticks now = clock.now();
        if (asked_at == 0) {
            asked_at = now;
            return {StepResult::Kind::wake_at, now - 1};
        }
        gap.store(now - asked_at);
        program.stop(0);
        return {StepResult::Kind::idle, 0};
    }
};

TEST(RealRunner, WakeAtPastStepsAgainPromptly) {
    Machine machine{CorePlan{}};
    Runner runner{machine};
    std::atomic<Ticks> gap{0};
    runner.emplace<LateAsker>(Placement::off_path, testkit::first_allowed_core(),
                              machine.clock(), runner.program(), gap);
    EXPECT_EQ(runner.run(), 0);
    // Stepped again, not left to sleep on a wait that wrapped around.
    EXPECT_LT(gap.load(), ms_to_ticks(machine.clock(), 1'000));
}

TEST(RealRunner, WakeAtMaxSleepsUntilStop) {
    Machine machine{CorePlan{}};
    Runner runner{machine};
    std::atomic<int> steps{0};
    const int core = testkit::first_allowed_core();
    runner.emplace<FarSleeper>(Placement::off_path, core, machine.clock(), steps, ~Ticks{0});
    runner.emplace<Stopper>(Placement::off_path, core, machine.clock(), runner.program(),
                            machine.clock().now() + ms_to_ticks(machine.clock(), 200),
                            std::vector<int>{0});
    const auto start = steady_clock::now();
    EXPECT_EQ(runner.run(), 0);
    // Ended by the stop at 200 ms, not by a wake time that never comes.
    EXPECT_LT(steady_clock::now() - start, milliseconds(10'000));
    EXPECT_LT(steps.load(), 3);
}

TEST(RealRunner, WaitNsRoundsUpAndSaturates) {
    constexpr std::uint64_t rate = 2'394'400'000;
    EXPECT_EQ(detail::wait_ns(100, 100, rate), 0U);
    EXPECT_EQ(detail::wait_ns(99, 100, rate), 0U);
    EXPECT_EQ(detail::wait_ns(101, 100, rate), 1U);  // never rounds a wait down to nothing
    EXPECT_EQ(detail::wait_ns(rate, 0, rate), 1'000'000'000U);
    // Past 2^64 / 10^9 ticks a 64 bit product would wrap; the wait is still exact.
    EXPECT_EQ(detail::wait_ns(18'446'744'074ULL, 0, rate), 7'704'119'644ULL);
    EXPECT_EQ(detail::wait_ns(~Ticks{0}, 0, rate), detail::longest_wait_ns);
}

// A hot counter; two of them on different threads must never share a cache line.
struct HotCounter {
    Program& program;
    std::uint64_t count = 0;
    StepResult step() {
        if (++count == 1000) {
            program.stop(0);
        }
        return {StepResult::Kind::worked, 0};
    }
};

TEST(RealRunner, ComponentsNeverShareACacheLine) {
    Machine machine{CorePlan{}};
    Runner runner{machine};
    const int core = testkit::first_allowed_core();
    auto& a = runner.emplace<HotCounter>(Placement::off_path, core, runner.program());
    auto& b = runner.emplace<HotCounter>(Placement::off_path, core, runner.program());
    const auto line = [](const void* p) { return reinterpret_cast<std::uintptr_t>(p) / 64; };
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(&a) % 64, 0U);
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(&b) % 64, 0U);
    EXPECT_NE(line(&a), line(&b));
    EXPECT_NE(line(&a.count), line(&b.count));
}

// A hot core belongs to one thread: a second hot component there, or the core's use by off path
// threads, would halt it for milliseconds at a time.
TEST(RealRunner, SharedHotCoreIsRefused) {
    const int core = testkit::first_allowed_core();
    {
        Machine machine{CorePlan{}};
        Runner runner{machine};
        runner.emplace<HotCounter>(Placement::hot, core, runner.program());
        runner.emplace<HotCounter>(Placement::hot, core, runner.program());
        testing::internal::CaptureStderr();
        EXPECT_EQ(runner.run(), 1);
        EXPECT_NE(testing::internal::GetCapturedStderr().find("hot core"), std::string::npos);
    }
    {
        Machine machine{CorePlan{{core}}};
        Runner runner{machine};
        runner.emplace<HotCounter>(Placement::hot, core, runner.program());
        testing::internal::CaptureStderr();
        EXPECT_EQ(runner.run(), 1);
        EXPECT_NE(testing::internal::GetCapturedStderr().find("hot core"), std::string::npos);
    }
}

// Returns idle until 100 ms have passed, counting its steps.
struct IdleCounter {
    Clock& clock;
    Program& program;
    Ticks end;
    int& steps;
    StepResult step() {
        ++steps;
        if (clock.now() >= end) {
            program.stop(0);
        }
        return {StepResult::Kind::idle, 0};
    }
};

// An idle component is stepped again after about 1 ms, so in 100 ms it steps dozens of times.
TEST(RealRunner, IdleComponentStepsAgainSoon) {
    Machine machine{CorePlan{}};
    Runner runner{machine};
    int steps = 0;
    runner.emplace<IdleCounter>(Placement::off_path, testkit::first_allowed_core(), machine.clock(),
                                runner.program(), machine.clock().now() + ms_to_ticks(machine.clock(), 100),
                                steps);
    EXPECT_EQ(runner.run(), 0);
    EXPECT_GE(steps, 20);
}

// Stops with a code a process exit status cannot hold.
struct BadStopper {
    Program& program;
    StepResult step() {
        program.stop(300);
        return {StepResult::Kind::idle, 0};
    }
};

// 300 would wrap to 44 in an exit status; a debug build stops on it, a release build reports 255.
TEST(RealRunner, ExitCodeOutOfRange) {
#ifdef DARKSTAR_ASSERTIONS
    GTEST_FLAG_SET(death_test_style, "threadsafe");
    EXPECT_DEATH(
        {
            Machine machine{CorePlan{}};
            Runner runner{machine};
            runner.emplace<BadStopper>(Placement::off_path, testkit::first_allowed_core(), runner.program());
            (void)runner.run();
        },
        "exit_code");
#else
    Machine machine{CorePlan{}};
    Runner runner{machine};
    runner.emplace<BadStopper>(Placement::off_path, testkit::first_allowed_core(), runner.program());
    EXPECT_EQ(runner.run(), 255);
#endif
}

// A helper process: its stderr goes to a file the test reads after it exits.
struct Child {
    pid_t pid = -1;
    std::string stderr_path;
};

Child spawn_helper(const std::vector<std::string>& args) {
    Child child;
    child.stderr_path = testing::TempDir() + "runner-helper-" + std::to_string(getpid()) + "-" +
                        std::to_string(steady_clock::now().time_since_epoch().count());
    std::vector<std::string> all{DARKSTAR_RUNNER_HELPER};
    all.insert(all.end(), args.begin(), args.end());
    std::vector<char*> argv;
    argv.reserve(all.size() + 1);
    for (auto& a : all) {
        argv.push_back(a.data());
    }
    argv.push_back(nullptr);
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_addopen(&actions, 2, child.stderr_path.c_str(),
                                     O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (posix_spawn(&child.pid, argv[0], &actions, nullptr, argv.data(), environ) != 0) {
        ADD_FAILURE() << "posix_spawn failed";
    }
    posix_spawn_file_actions_destroy(&actions);
    return child;
}

// Waits up to limit for the child; returns its wait status, or -1 if it is still running.
int wait_for(const Child& child, milliseconds limit) {
    const auto deadline = steady_clock::now() + limit;
    int status = 0;
    do {
        if (waitpid(child.pid, &status, WNOHANG) == child.pid) {
            return status;
        }
        std::this_thread::sleep_for(milliseconds(5));
    } while (steady_clock::now() < deadline);
    return -1;
}

std::string read_all(const std::string& path) {
    std::ifstream in(path);
    std::stringstream text;
    text << in.rdbuf();
    return text.str();
}

void reap(const Child& child) {
    if (waitpid(child.pid, nullptr, WNOHANG) == 0) {
        kill(child.pid, SIGKILL);
        waitpid(child.pid, nullptr, 0);
    }
}

// Waits up to 10 s for a file the helper creates once its loop runs.
bool wait_for_file(const std::string& path) {
    const auto deadline = steady_clock::now() + std::chrono::seconds(10);
    while (access(path.c_str(), F_OK) != 0 && steady_clock::now() < deadline) {
        std::this_thread::sleep_for(milliseconds(5));
    }
    return access(path.c_str(), F_OK) == 0;
}

TEST(RealRunner, TermWithFileReturnsZero) {
    const testkit::ScratchDir dir("runner-term");
    Child child = spawn_helper({"--mode", "term-with-file", "--dir", dir.path(), "--flag", dir.file("flag")});
    // Signal only once the helper holds its file and steps, so the file helper thread exists.
    ASSERT_TRUE(wait_for_file(dir.file("flag.ready"))) << "the helper never started its loop";
    kill(child.pid, SIGTERM);
    const int status = wait_for(child, milliseconds(1000));
    reap(child);
    const std::string stderr_text = read_all(child.stderr_path);
    std::remove(child.stderr_path.c_str());
    ASSERT_NE(status, -1);
    ASSERT_TRUE(WIFEXITED(status)) << stderr_text;
    EXPECT_EQ(WEXITSTATUS(status), 0);
}

TEST(RealRunner, CrashStillReportsUnderSanitizers) {
#if defined(__has_feature)
#if __has_feature(address_sanitizer) || __has_feature(thread_sanitizer)
    Child child = spawn_helper({"--mode", "crash"});
    const int status = wait_for(child, milliseconds(10'000));
    reap(child);
    const std::string stderr_text = read_all(child.stderr_path);
    std::remove(child.stderr_path.c_str());
    ASSERT_NE(status, -1);
    EXPECT_NE(stderr_text.find("Sanitizer"), std::string::npos);
    return;
#endif
#endif
    GTEST_SKIP() << "no sanitizer in this build";
}

TEST(RealRunner, StopContinueKeepsRunning) {
    const std::string flag = testing::TempDir() + "runner-flag-" + std::to_string(getpid());
    const std::string ready = flag + ".ready";
    std::remove(flag.c_str());
    std::remove(ready.c_str());
    Child child = spawn_helper({"--mode", "stop-cont", "--flag", flag});
    // Stop it only once it is in its loop, waiting inside epoll, not still starting up.
    const auto deadline = steady_clock::now() + std::chrono::seconds(10);
    while (access(ready.c_str(), F_OK) != 0 && steady_clock::now() < deadline) {
        std::this_thread::sleep_for(milliseconds(5));
    }
    ASSERT_EQ(access(ready.c_str(), F_OK), 0) << "the helper never started its loop";
    std::this_thread::sleep_for(milliseconds(50));
    kill(child.pid, SIGSTOP);
    std::this_thread::sleep_for(milliseconds(100));
    kill(child.pid, SIGCONT);
    std::this_thread::sleep_for(milliseconds(200));
    EXPECT_EQ(wait_for(child, milliseconds(0)), -1) << "the helper ended after SIGCONT";
    std::ofstream(flag).put('x');
    const int status = wait_for(child, milliseconds(2000));
    reap(child);
    std::remove(flag.c_str());
    std::remove(ready.c_str());
    const std::string stderr_text = read_all(child.stderr_path);
    std::remove(child.stderr_path.c_str());
    ASSERT_NE(status, -1);
    ASSERT_TRUE(WIFEXITED(status)) << stderr_text;
    EXPECT_EQ(WEXITSTATUS(status), 0);
}

TEST(RealRunner, TermBeforeRunStopsWithZero) {
    Child child = spawn_helper({"--mode", "term-before-run"});
    std::this_thread::sleep_for(milliseconds(100));
    kill(child.pid, SIGTERM);
    const int status = wait_for(child, milliseconds(1500));
    reap(child);
    const std::string stderr_text = read_all(child.stderr_path);
    std::remove(child.stderr_path.c_str());
    ASSERT_NE(status, -1);
    ASSERT_TRUE(WIFEXITED(status)) << stderr_text;
    EXPECT_EQ(WEXITSTATUS(status), 0);
}

}  // namespace
}  // namespace darkstar::platform
