// A program built through program_main, for the runner tests that need a real process.
#include "darkstar/platform/Machine.h"
#include "darkstar/platform/ProgramMain.h"
#include "darkstar/platform/Runner.h"
#include "darkstar/testkit/Cores.h"

#include <chrono>
#include <fcntl.h>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <unistd.h>

namespace {

using namespace darkstar::platform;

struct HelperConfig {
    std::string mode;
    std::string flag;
    std::string dir;
};

// Holds a file and idles; creates its ready marker, if it has one, on its first step.
struct Idle {
    std::optional<File> held;
    std::string ready{};
    StepResult step() {
        if (!ready.empty()) {
            close(open(ready.c_str(), O_WRONLY | O_CREAT | O_CLOEXEC, 0644));
            ready.clear();
        }
        return {StepResult::Kind::idle, 0};
    }
};

struct Crasher {
    int steps = 0;
    StepResult step() {
        if (++steps == 3) {
            volatile int* volatile target = nullptr;
            *target = 1;  // NOLINT(clang-analyzer-core.NullDereference): the crash under test
        }
        return {StepResult::Kind::idle, 0};
    }
};

// Creates <flag>.ready on its first step, so the test knows it is in its loop; stops with 0
// once the flag file exists.
struct FlagWatcher {
    Program& program;
    std::string flag;
    bool ready = false;
    StepResult step() {
        if (!ready) {
            const std::string marker = flag + ".ready";
            close(open(marker.c_str(), O_WRONLY | O_CREAT | O_CLOEXEC, 0644));
            ready = true;
        }
        if (access(flag.c_str(), F_OK) == 0) {
            program.stop(0);
        }
        return {StepResult::Kind::idle, 0};
    }
};

std::expected<HelperConfig, std::string> parse(std::span<char* const> args) {
    HelperConfig config;
    for (std::size_t i = 0; i + 1 < args.size(); i += 2) {
        const std::string_view key = args[i];
        if (key == "--mode") {
            config.mode = args[i + 1];
        } else if (key == "--flag") {
            config.flag = args[i + 1];
        } else if (key == "--dir") {
            config.dir = args[i + 1];
        } else {
            return std::unexpected("unknown option " + std::string(key));
        }
    }
    if (config.mode.empty()) {
        return std::unexpected("--mode is required");
    }
    return config;
}

CorePlan cores(const HelperConfig&) { return CorePlan{{darkstar::testkit::first_allowed_core()}}; }

std::expected<void, Error> assemble(Machine& machine, Runner& runner, const HelperConfig& config) {
    const int core = darkstar::testkit::first_allowed_core();
    if (config.mode == "term-with-file") {
        auto file = machine.open_file(config.dir + "/held-" + std::to_string(getpid()), true);
        if (!file) {
            return std::unexpected(file.error());
        }
        runner.emplace<Idle>(Placement::off_path, core, std::optional<File>(std::move(*file)),
                             config.flag.empty() ? std::string() : config.flag + ".ready");
    } else if (config.mode == "crash") {
        runner.emplace<Crasher>(Placement::off_path, core);
    } else if (config.mode == "stop-cont") {
        runner.emplace<FlagWatcher>(Placement::off_path, core, runner.program(), config.flag);
    } else if (config.mode == "term-before-run") {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        runner.emplace<Idle>(Placement::off_path, core);
    } else {
        return std::unexpected(Error{Error::Kind::invalid, Error::Operation::open, 0});
    }
    return {};
}

}  // namespace

int main(int argc, char** argv) { return program_main<HelperConfig>(argc, argv, parse, cores, assemble); }
