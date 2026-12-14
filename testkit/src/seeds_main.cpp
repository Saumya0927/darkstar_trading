// darkstar_seeds: runs a scenario over many seeds, one process per run, at most --jobs at once.
// A failing run is run again once, writing its event log, as one more job: a different result is
// reported as non deterministic, which is itself a bug. A run past the scenario's wall clock limit
// is hung. A passing run's output is removed, so a night of seeds leaves only its failures.
#include "darkstar/testkit/Seed.h"

#include <algorithm>
#include <cerrno>
#include <charconv>
#include <chrono>
#include <cinttypes>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <limits>
#include <poll.h>
#include <spawn.h>
#include <string>
#include <string_view>
#include <sys/wait.h>
#include <system_error>
#include <unistd.h>
#include <vector>

// This glibc's sys/pidfd.h declares its functions without C linkage.
extern "C" {
#include <sys/pidfd.h>
}

extern char** environ;

namespace {

using clock_type = std::chrono::steady_clock;

struct Options {
    std::string scenario;
    std::uint64_t seeds = 1;
    std::uint64_t first = 0;
    bool have_first = false;
    std::uint64_t jobs = 1;
    std::string sim;
    std::string out = "seed-runs";
};

// How one run ended.
struct Ending {
    enum class Kind : std::uint8_t { passed, failed, crash, hung, not_started } kind;
    int detail;  // the exit code or the signal
};

// A run to start: a seed's first run, or the confirming run of a failure.
struct Job {
    std::uint64_t seed;
    bool confirm = false;
    Ending first{};          // confirm: how the first run ended
    std::string first_output{};
};

struct Running {
    Job job;
    pid_t pid;
    int pidfd;  // readable once the process exits, so the runner sleeps in poll until then
    clock_type::time_point deadline;
    std::string output;
};

bool parse_number(std::string_view text, std::uint64_t& out) {
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), out);
    return error == std::errc{} && end == text.data() + text.size();
}

pid_t spawn(const std::vector<std::string>& args, const std::string& output) {
    std::vector<std::string> copy(args);
    std::vector<char*> argv;
    argv.reserve(copy.size() + 1);
    for (auto& a : copy) {
        argv.push_back(a.data());
    }
    argv.push_back(nullptr);
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_addopen(&actions, 1, output.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    posix_spawn_file_actions_adddup2(&actions, 1, 2);
    pid_t pid = -1;
    const int rc = posix_spawn(&pid, argv[0], &actions, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&actions);
    return rc == 0 ? pid : -1;
}

Ending ending_of(int status) {
    if (WIFSIGNALED(status)) {
        return {Ending::Kind::crash, WTERMSIG(status)};
    }
    const int code = WEXITSTATUS(status);
    if (code == 0) {
        return {Ending::Kind::passed, 0};
    }
    if (code == 3) {
        return {Ending::Kind::hung, 3};  // the hung step watchdog
    }
    return {code == 1 ? Ending::Kind::failed : Ending::Kind::crash, code};
}

std::string last_result_line(const std::string& path) {
    std::ifstream in(path);
    std::string line, result;
    while (std::getline(in, line)) {
        if (line.starts_with("result=")) {
            result = line;
        }
    }
    return result;
}

const char* kind_name(Ending::Kind kind) {
    switch (kind) {
    case Ending::Kind::passed:
        return "passed";
    case Ending::Kind::failed:
        return "failed";
    case Ending::Kind::crash:
        return "crash";
    case Ending::Kind::hung:
        return "hung";
    case Ending::Kind::not_started:
        return "not_started";
    }
    return "unknown";
}

int limit_of(const Options& o) {
    const std::string listing = o.out + "/scenarios.txt";
    const pid_t pid = spawn({o.sim, "--list"}, listing);
    int status = 0;
    if (pid < 0 || waitpid(pid, &status, 0) != pid || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        return -1;
    }
    std::ifstream in(listing);
    std::string name;
    int limit = 0;
    while (in >> name >> limit) {
        if (name == o.scenario) {
            return limit;
        }
    }
    return -1;
}

int usage() {
    std::fprintf(stderr, "usage: darkstar_seeds --scenario <name> --seeds <count> [--first <seed>] "
                         "[--jobs <n>] [--sim <path>] [--out <dir>]\n");
    return 2;
}

}  // namespace

int main(int argc, char** argv) {
    Options o;
    o.sim = (std::filesystem::path(argv[0]).parent_path() / "darkstar_sim").string();
    for (int i = 1; i + 1 < argc; i += 2) {
        const std::string_view key = argv[i];
        const std::string_view value = argv[i + 1];
        bool ok = true;
        if (key == "--scenario") {
            o.scenario = value;
        } else if (key == "--seeds") {
            ok = parse_number(value, o.seeds);
        } else if (key == "--first") {
            ok = parse_number(value, o.first);
            o.have_first = true;
        } else if (key == "--jobs") {
            ok = parse_number(value, o.jobs) && o.jobs > 0;
        } else if (key == "--sim") {
            o.sim = value;
        } else if (key == "--out") {
            o.out = value;
        } else {
            ok = false;
        }
        if (!ok) {
            return usage();
        }
    }
    if (o.scenario.empty() || argc % 2 == 0) {
        return usage();
    }
    if (!o.have_first) {
        o.first = darkstar::testkit::fnv1a64(o.scenario);
    }
    std::error_code made;
    std::filesystem::create_directories(o.out, made);
    if (made) {
        std::fprintf(stderr, "cannot create %s: %s\n", o.out.c_str(), made.message().c_str());
        return 2;
    }
    const int limit = limit_of(o);
    if (limit < 0) {
        std::fprintf(stderr, "no scenario %s in %s --list\n", o.scenario.c_str(), o.sim.c_str());
        return 2;
    }
    std::deque<Job> queue;
    std::vector<Running> running;
    std::uint64_t next = 0, passed = 0, failed = 0;
    const auto name = [&](std::uint64_t seed, const char* suffix) {
        return o.out + "/" + o.scenario + "-" + std::to_string(seed) + suffix;
    };
    const auto report = [&](std::uint64_t seed, const char* kind, const std::string& output,
                            const std::string& log) {
        std::printf("FAIL scenario=%s seed=%" PRIu64 " kind=%s output=%s log=%s replay: %s --scenario %s "
                    "--seed %" PRIu64 "\n",
                    o.scenario.c_str(), seed, kind, output.c_str(), log.c_str(), o.sim.c_str(),
                    o.scenario.c_str(), seed);
        std::fflush(stdout);
        ++failed;
    };
    const auto start = [&](Job job) {
        std::vector<std::string> args{o.sim, "--scenario", o.scenario, "--seed", std::to_string(job.seed)};
        if (job.confirm) {
            args.insert(args.end(), {"--log", name(job.seed, ".log")});
        }
        std::string output = name(job.seed, job.confirm ? ".confirm.txt" : ".txt");
        const pid_t pid = spawn(args, output);
        const int pidfd = pid < 0 ? -1 : pidfd_open(pid, 0);
        // Writing the event log slows a confirming run; it gets three times the limit.
        const auto allowed = std::chrono::seconds(job.confirm ? 3 * limit : limit);
        running.push_back(Running{std::move(job), pid, pidfd, clock_type::now() + allowed, std::move(output)});
    };
    const auto finish = [&](Running& r, Ending ending) {
        if (ending.kind == Ending::Kind::not_started) {
            // The runner's own failure, never the scenario's: counted as failed, never confirmed,
            // and nothing at the output path is touched.
            report(r.job.seed, "not_started", r.job.confirm ? r.job.first_output : "", "");
            return;
        }
        if (!r.job.confirm) {
            if (ending.kind == Ending::Kind::passed) {
                ++passed;
                std::error_code ignored;  // a leftover file is harmless; stopping the night is not
                std::filesystem::remove(r.output, ignored);
            } else if (ending.kind == Ending::Kind::hung) {
                report(r.job.seed, "hung", r.output, "");
            } else {
                // Confirmed next, ahead of seeds not yet started.
                queue.push_front(Job{r.job.seed, true, ending, r.output});
            }
            return;
        }
        if (ending.kind == Ending::Kind::hung && ending.detail == 0) {
            // The runner's limit stopped the replay, so it says nothing either way about determinism;
            // a hung step the watchdog caught (detail 3) is a different result and is compared below.
            report(r.job.seed, "unconfirmed", r.job.first_output, name(r.job.seed, ".log"));
            return;
        }
        const bool same = ending.kind == r.job.first.kind && ending.detail == r.job.first.detail &&
                          last_result_line(r.output) == last_result_line(r.job.first_output);
        report(r.job.seed, same ? kind_name(r.job.first.kind) : "nondeterministic", r.job.first_output,
               name(r.job.seed, ".log"));
    };
    std::vector<pollfd> fds;
    while (next < o.seeds || !queue.empty() || !running.empty()) {
        while (running.size() < o.jobs && (!queue.empty() || next < o.seeds)) {
            if (!queue.empty()) {
                start(std::move(queue.front()));
                queue.pop_front();
            } else {
                start(Job{o.first + next++});
            }
        }
        // Sleep until a run exits or the earliest deadline passes.
        fds.clear();
        auto earliest = clock_type::time_point::max();
        for (const Running& r : running) {
            fds.push_back(pollfd{r.pidfd, POLLIN, 0});
            // A run that could not start has nothing to wait for; one without a process descriptor
            // is checked every 10 ms instead of when it exits.
            const auto check = r.pid < 0    ? clock_type::now()
                               : r.pidfd < 0 ? clock_type::now() + std::chrono::milliseconds(10)
                                             : r.deadline;
            earliest = std::min(earliest, check);
        }
        const auto wait = std::chrono::ceil<std::chrono::milliseconds>(earliest - clock_type::now());
        const auto wait_ms = std::clamp<std::int64_t>(wait.count(), 0, std::numeric_limits<int>::max());
        if (poll(fds.data(), fds.size(), static_cast<int>(wait_ms)) < 0 && errno != EINTR) {
            std::perror("poll");
            for (const Running& r : running) {  // leave no run behind
                if (r.pid > 0) {
                    kill(r.pid, SIGKILL);
                    waitpid(r.pid, nullptr, 0);
                }
            }
            return 2;
        }
        const auto now = clock_type::now();
        for (std::size_t i = 0; i < running.size();) {
            Running& r = running[i];
            Ending ending{Ending::Kind::not_started, -1};
            if (r.pid >= 0) {
                int status = 0;
                const pid_t done = waitpid(r.pid, &status, WNOHANG);
                if (done == 0 && now < r.deadline) {
                    ++i;
                    continue;
                }
                if (done == 0) {
                    kill(r.pid, SIGKILL);
                    waitpid(r.pid, &status, 0);
                    ending = {Ending::Kind::hung, 0};
                } else if (done == r.pid) {
                    ending = ending_of(status);
                } else {
                    ending = {Ending::Kind::crash, -1};  // could not be waited for
                }
            }
            if (r.pidfd >= 0) {
                close(r.pidfd);
            }
            Running finished = std::move(r);
            running.erase(running.begin() + static_cast<std::ptrdiff_t>(i));
            finish(finished, ending);
        }
    }
    std::printf("seeds=%" PRIu64 " passed=%" PRIu64 " failed=%" PRIu64 "\n", o.seeds, passed, failed);
    return failed == 0 ? 0 : 1;
}
