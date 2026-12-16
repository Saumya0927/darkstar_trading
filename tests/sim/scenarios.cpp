#include "darkstar/platform/Machine.h"
#include "darkstar/platform/World.h"
#include "darkstar/sample/Config.h"
#include "darkstar/sample/Ping.h"
#include "darkstar/sample/Pong.h"
#include "darkstar/testkit/RunWorld.h"
#include "darkstar/testkit/Scenario.h"
#include "darkstar/testkit/Seed.h"

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace darkstar::tests {
namespace {

constexpr std::int64_t second = 1'000'000'000;

std::uint64_t file_hash(const std::vector<std::byte>& bytes) {
    return testkit::fnv1a64(std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
}

// Ping on m1 sends 1,000 pings to pong on m2 over the seed's network. A seed may run m1's counter as
// slow as 1/1.378 of nominal, and ping counts its 10 ms beat in its own ticks, so the pings can take
// 13.8 s of simulated time; the run lasts 15 s.
testkit::ScenarioResult ping_pair(std::uint64_t seed, const std::string& log_path) {
    std::optional<testkit::FileSink> sink;
    if (!log_path.empty()) {
        sink.emplace(log_path);
    }
    platform::World world(platform::WorldConfig{seed, 15 * second, nullptr, sink ? &*sink : nullptr});
    platform::Machine& m1 = world.add_machine("m1");
    platform::Machine& m2 = world.add_machine("m2");
    const platform::Endpoint pong_at{.address = world.address(m2), .port = 9001};
    world.start(m2, "pong", sample::assemble_pong, sample::PongConfig{.local = pong_at, .core = 1});
    world.start(m1, "ping", sample::assemble_ping,
                sample::PingConfig{.local = {.address = world.address(m1), .port = 9000}, .pong = pong_at,
                                   .count = 1000, .path = "pings.bin", .core = 1});
    const platform::RunResult run = testkit::run_world(world);

    testkit::ScenarioResult result{run.passed, run.failures, world.events().hash(), {}};
    for (const platform::ProgramExit& exit : run.exits) {
        if (exit.program == "ping" && exit.code != 0) {
            result.passed = false;
            result.failures.push_back(exit.code < 0 ? "ping was still running when the run ended"
                                                    : "ping exited with code " + std::to_string(exit.code));
        }
    }
    result.file_hashes.emplace_back("m1/pings.bin", file_hash(world.file(m1, "pings.bin")));
    return result;
}

constexpr std::array<testkit::Scenario, 1> all{{
    {"ping_pair", 60, ping_pair},
}};

}  // namespace

std::span<const testkit::Scenario> scenarios() { return all; }

}  // namespace darkstar::tests
