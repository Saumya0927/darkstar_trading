// The seed runner against fake scenarios that pass, fail, crash, change their result between
// runs, and hang. It starts real processes, so it is a real platform test.
#include "darkstar/testkit/ScratchDir.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <spawn.h>
#include <sstream>
#include <string>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

extern char** environ;

namespace {

struct Ran {
    int exit_code;
    std::string output;
    double seconds;
};

// A scratch folder that outlives one test's runs and is removed at its end.
struct Dir {
    darkstar::testkit::ScratchDir scratch;
    explicit Dir(const char* name) : scratch(std::string("seeds-") + name) {}
};

std::string read_all(const std::string& path) {
    std::ifstream in(path);
    std::stringstream text;
    text << in.rdbuf();
    return text.str();
}

// Runs darkstar_seeds against the fake scenarios, its output to a file, with extra environment.
Ran run_seeds(const std::vector<std::string>& args, const std::string& out_dir,
              const std::vector<std::string>& env = {}) {
    std::vector<std::string> all{DARKSTAR_SEEDS, "--sim", DARKSTAR_FAKE_SIM, "--out", out_dir};
    all.insert(all.end(), args.begin(), args.end());
    std::vector<char*> argv;
    argv.reserve(all.size() + 1);
    for (auto& a : all) {
        argv.push_back(a.data());
    }
    argv.push_back(nullptr);
    std::vector<std::string> environment(env);
    for (char** e = environ; *e != nullptr; ++e) {
        environment.emplace_back(*e);
    }
    std::vector<char*> envp;
    envp.reserve(environment.size() + 1);
    for (auto& e : environment) {
        envp.push_back(e.data());
    }
    envp.push_back(nullptr);
    const std::string output_path = out_dir + "/runner-output.txt";
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_addopen(&actions, 1, output_path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    posix_spawn_file_actions_adddup2(&actions, 1, 2);
    const auto start = std::chrono::steady_clock::now();
    pid_t pid = -1;
    const int spawned = posix_spawn(&pid, argv[0], &actions, nullptr, argv.data(), envp.data());
    posix_spawn_file_actions_destroy(&actions);
    if (spawned != 0) {
        ADD_FAILURE() << "posix_spawn failed";
        return {-1, "", 0};
    }
    int status = 0;
    waitpid(pid, &status, 0);
    const double seconds =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    return {WIFEXITED(status) ? WEXITSTATUS(status) : -1, read_all(output_path), seconds};
}

TEST(Seeds, CrashLeavesIdentityAndReplay) {
    const Dir scratch("crash");
    const std::string& dir = scratch.scratch.path();
    const Ran ran = run_seeds({"--scenario", "crash", "--seeds", "1", "--first", "5", "--jobs", "1"}, dir);
    EXPECT_EQ(ran.exit_code, 1);
    EXPECT_NE(ran.output.find("FAIL scenario=crash seed=5 kind=crash"), std::string::npos) << ran.output;
    const std::string run_output = read_all(dir + "/crash-5.txt");
    EXPECT_NE(run_output.find("run scenario=crash seed=5"), std::string::npos) << run_output;
    EXPECT_NE(run_output.find("replay: "), std::string::npos) << run_output;
}

TEST(Seeds, FlakyIsNondeterministic) {
    const Dir scratch("flaky");
    const std::string& dir = scratch.scratch.path();
    const Ran ran = run_seeds({"--scenario", "flaky", "--seeds", "1", "--first", "9", "--jobs", "1"}, dir,
                              {"DARKSTAR_FAKE_DIR=" + dir});
    EXPECT_EQ(ran.exit_code, 1);
    EXPECT_NE(ran.output.find("kind=nondeterministic"), std::string::npos) << ran.output;
}

TEST(Seeds, HangIsReportedHung) {
    const Dir scratch("hang");
    const std::string& dir = scratch.scratch.path();
    const Ran ran = run_seeds({"--scenario", "hang", "--seeds", "1", "--first", "1", "--jobs", "1"}, dir);
    EXPECT_EQ(ran.exit_code, 1);
    EXPECT_NE(ran.output.find("kind=hung"), std::string::npos) << ran.output;
    EXPECT_LT(ran.seconds, 5.0);
    // A hang is reported at once; running it again would only hang again.
    EXPECT_FALSE(std::filesystem::exists(dir + "/hang-1.confirm.txt"));
}

// A run that cannot even start (here its output path is a folder) is a failure of the runner's
// own, never a pass, and nothing in the way is removed.
TEST(Seeds, RunThatCannotStartIsNotAPass) {
    const Dir scratch("nostart");
    const std::string& dir = scratch.scratch.path();
    std::filesystem::create_directories(dir + "/fail-3.txt");
    const Ran ran = run_seeds({"--scenario", "fail", "--seeds", "1", "--first", "3", "--jobs", "1"}, dir);
    EXPECT_EQ(ran.exit_code, 1);
    EXPECT_NE(ran.output.find("kind=not_started"), std::string::npos) << ran.output;
    EXPECT_NE(ran.output.find("seeds=1 passed=0 failed=1"), std::string::npos) << ran.output;
    EXPECT_TRUE(std::filesystem::is_directory(dir + "/fail-3.txt"));
}

// Writing the whole event log makes a confirming run slower; it gets more time, so a failure that
// repeats exactly is not reported as non deterministic.
TEST(Seeds, SlowConfirmIsStillConfirmed) {
    const Dir scratch("slowconfirm");
    const std::string& dir = scratch.scratch.path();
    const Ran ran = run_seeds({"--scenario", "slow_confirm", "--seeds", "1", "--first", "2", "--jobs", "1"}, dir);
    EXPECT_EQ(ran.exit_code, 1);
    EXPECT_NE(ran.output.find("kind=failed"), std::string::npos) << ran.output;
}

// The hung step watchdog's exit code is a hang too, not a failure to confirm.
TEST(Seeds, WatchdogExitIsHung) {
    const Dir scratch("watchdog");
    const std::string& dir = scratch.scratch.path();
    const Ran ran = run_seeds({"--scenario", "watchdog", "--seeds", "1", "--first", "1", "--jobs", "1"}, dir);
    EXPECT_EQ(ran.exit_code, 1);
    EXPECT_NE(ran.output.find("kind=hung"), std::string::npos) << ran.output;
    EXPECT_FALSE(std::filesystem::exists(dir + "/watchdog-1.confirm.txt"));
}

// Same exit code twice, different event log hash: the confirming run compares the result line.
TEST(Seeds, HashDriftIsNondeterministic) {
    const Dir scratch("drift");
    const std::string& dir = scratch.scratch.path();
    const Ran ran = run_seeds({"--scenario", "hash_drift", "--seeds", "1", "--first", "4", "--jobs", "1"},
                              dir, {"DARKSTAR_FAKE_DIR=" + dir});
    EXPECT_EQ(ran.exit_code, 1);
    EXPECT_NE(ran.output.find("kind=nondeterministic"), std::string::npos) << ran.output;
}

TEST(Seeds, AllPassExitsZero) {
    const Dir scratch("pass");
    const std::string& dir = scratch.scratch.path();
    const Ran ran = run_seeds({"--scenario", "pass", "--seeds", "20", "--first", "100", "--jobs", "4"}, dir);
    EXPECT_EQ(ran.exit_code, 0) << ran.output;
    EXPECT_NE(ran.output.find("seeds=20 passed=20 failed=0"), std::string::npos) << ran.output;
}

// A night of passing seeds must not leave millions of files: a passing run's output is removed.
TEST(Seeds, PassingRunsLeaveNoOutput) {
    const Dir scratch("clean");
    const std::string& dir = scratch.scratch.path();
    const Ran ran = run_seeds({"--scenario", "pass", "--seeds", "20", "--first", "100", "--jobs", "4"}, dir);
    ASSERT_EQ(ran.exit_code, 0) << ran.output;
    std::vector<std::string> left;
    for (const auto& entry : std::filesystem::directory_iterator(dir)) {
        left.push_back(entry.path().filename().string());
    }
    std::sort(left.begin(), left.end());
    EXPECT_EQ(left, (std::vector<std::string>{"runner-output.txt", "scenarios.txt"}));
}

// Confirming a failure is one more job in the pool, not a wait that stops every other run: four
// failing seeds of half a second each, four at a time, take about 1 s, not 2.5 s.
TEST(Seeds, ConfirmRunsShareThePool) {
    const Dir scratch("confirm");
    const std::string& dir = scratch.scratch.path();
    const Ran ran =
        run_seeds({"--scenario", "slow_fail", "--seeds", "4", "--first", "1", "--jobs", "4"}, dir);
    EXPECT_EQ(ran.exit_code, 1);
    EXPECT_NE(ran.output.find("seeds=4 passed=0 failed=4"), std::string::npos) << ran.output;
    EXPECT_LT(ran.seconds, 1.8) << ran.output;
}

TEST(Seeds, FailIsConfirmedAndLogged) {
    const Dir scratch("fail");
    const std::string& dir = scratch.scratch.path();
    const Ran ran = run_seeds({"--scenario", "fail", "--seeds", "1", "--first", "3", "--jobs", "1"}, dir);
    EXPECT_EQ(ran.exit_code, 1);
    EXPECT_NE(ran.output.find("kind=failed"), std::string::npos) << ran.output;
    const std::string log = dir + "/fail-3.log";
    ASSERT_TRUE(std::filesystem::exists(log)) << ran.output;
    EXPECT_GT(std::filesystem::file_size(log), 0U);
    EXPECT_EQ(std::filesystem::file_size(log) % 32, 0U);
}

}  // namespace
