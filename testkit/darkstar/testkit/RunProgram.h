#pragma once

#include "darkstar/platform/Error.h"
#include "darkstar/platform/Machine.h"
#include "darkstar/platform/Runner.h"

#include <cstdint>
#include <expected>
#include <functional>
#include <string>
#include <string_view>

namespace darkstar::testkit {

struct RunOptions {
    bool perfect_network = false;  // no loss or duplication on simulated links
};

using Assembled = std::function<std::expected<void, platform::Error>(platform::Machine&,
                                                                     platform::Runner&)>;

// Runs one program on this build's platform and returns its exit code. 100 means it didn't stop
// within 30 s real or 60 s simulated, 101 that assemble failed, 102 any other sim failure.
int run_assembled(const Assembled& assemble, RunOptions options);

template <class Config>
int run_program(std::expected<void, platform::Error> (*assemble)(platform::Machine&,
                                                                 platform::Runner&, const Config&),
                const Config& config, RunOptions options = {}) {
    return run_assembled(
        [&](platform::Machine& machine, platform::Runner& runner) {
            return assemble(machine, runner, config);
        },
        options);
}

// Address a program binds to reach itself. Loopback on real, the machine's own in simulation.
std::uint32_t local_address(const platform::Machine& machine);

// Path for a test file, in a temporary folder on real or on the simulated disk in simulation.
std::string scratch_path(std::string_view name);

}  // namespace darkstar::testkit
