#include "darkstar/testkit/RunProgram.h"

#include "darkstar/platform/World.h"
#include "darkstar/testkit/RunWorld.h"
#include "darkstar/testkit/Seed.h"

#include <string>

namespace darkstar::testkit {

namespace {

platform::World* current_world = nullptr;  // the world local_address answers for

std::expected<void, platform::Error> call(platform::Machine& machine, platform::Runner& runner,
                                          const Assembled* const& assemble) {
    return (*assemble)(machine, runner);
}

}  // namespace

int run_assembled(const Assembled& assemble, RunOptions options) {
    constexpr std::int64_t minute_ns = 60'000'000'000;
    platform::World world(platform::WorldConfig{seed(), minute_ns, nullptr, nullptr});
    platform::Machine& machine = world.add_machine("m1");
    if (options.perfect_network) {
        world.set_link(machine, machine, platform::LinkSettings{5'000, 0, 0, 0});
    }
    current_world = &world;
    world.start(machine, "contract", call, &assemble);
    const platform::RunResult result = run_world(world);
    current_world = nullptr;
    if (!result.failures.empty()) {
        return result.failures.front().starts_with("assemble") ? 101 : 102;
    }
    const int code = result.exits.front().code;
    return code < 0 ? 100 : code;
}

std::uint32_t local_address(const platform::Machine& machine) {
    return current_world->address(machine);
}

std::string scratch_path(std::string_view name) { return "contract/" + std::string(name); }

}  // namespace darkstar::testkit
