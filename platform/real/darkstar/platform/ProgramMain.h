#pragma once

#include "darkstar/platform/CorePlan.h"
#include "darkstar/platform/Error.h"
#include "darkstar/platform/Machine.h"
#include "darkstar/platform/Runner.h"

#include <algorithm>
#include <array>
#include <expected>
#include <span>
#include <string>
#include <string_view>

namespace darkstar::platform {

// Blocks SIGINT and SIGTERM in the calling thread; every thread created later inherits it.
void block_stop_signals() noexcept;
void report_usage(const std::string& message) noexcept;  // to stderr: the command line was wrong
void report_help(const std::string& message) noexcept;   // to stdout: the usage was asked for
void report_failure(const Error& error) noexcept;

// A real program's main: block the stop signals before anything exists, parse, assemble, run.
// A parser answers a command line of only --help with its usage line, as its error; --help
// anywhere prints that line to stdout and exits 0, and any other parse error exits 2.
template <class Config>
int program_main(int argc, char** argv,
                 std::expected<Config, std::string> (*parse)(std::span<char* const> args),
                 CorePlan (*cores)(const Config& config),
                 std::expected<void, Error> (*assemble)(Machine&, Runner&, const Config&)) {
    block_stop_signals();
    const std::span<char* const> args(argv + 1, static_cast<std::size_t>(argc - 1));
    if (std::ranges::any_of(args, [](const char* arg) { return std::string_view(arg) == "--help"; })) {
        std::array<char, 7> help{"--help"};
        const std::array<char*, 1> only{help.data()};
        if (const auto usage = parse(only); !usage) {
            report_help(usage.error());
        }
        return 0;
    }
    const auto config = parse(args);
    if (!config) {
        report_usage(config.error());
        return 2;
    }
    Machine machine{cores(*config)};
    Runner runner{machine};
    if (auto assembled = assemble(machine, runner, *config); !assembled) {
        report_failure(assembled.error());
        return 1;
    }
    return runner.run();
}

}  // namespace darkstar::platform
