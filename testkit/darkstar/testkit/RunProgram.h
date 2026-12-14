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
    bool perfect_network = false;  // simulation: no loss or duplication on any link
};

using Assembled = std::function<std::expected<void, platform::Error>(platform::Machine&,
                                                                     platform::Runner&)>;

// Runs one program on this build's platform and returns its exit code: 100 if it never
// stopped within 30 s (real) or 60 s of simulated time, 101 if its assemble failed.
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

// The address a program binds to reach itself: loopback for real, the machine's in simulation.
std::uint32_t local_address(const platform::Machine& machine);

// A file path no other test uses: a fresh temporary folder for real, a name in simulation.
std::string scratch_path(std::string_view name);

}  // namespace darkstar::testkit
