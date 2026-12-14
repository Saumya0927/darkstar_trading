#pragma once

#include "darkstar/platform/CorePlan.h"
#include "darkstar/platform/Error.h"
#include "darkstar/platform/Machine.h"
#include "darkstar/platform/Runner.h"

#include <expected>
#include <span>
#include <string>

namespace darkstar::platform {

// Blocks SIGINT and SIGTERM in the calling thread; every thread created later inherits it.
void block_stop_signals() noexcept;
void report_usage(const std::string& message) noexcept;
void report_failure(const Error& error) noexcept;

// A real program's main: block the stop signals before anything exists, parse, assemble, run.
template <class Config>
int program_main(int argc, char** argv,
                 std::expected<Config, std::string> (*parse)(std::span<char* const> args),
                 CorePlan (*cores)(const Config& config),
                 std::expected<void, Error> (*assemble)(Machine&, Runner&, const Config&)) {
    block_stop_signals();
    const auto config = parse(std::span<char* const>(argv + 1, static_cast<std::size_t>(argc - 1)));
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
