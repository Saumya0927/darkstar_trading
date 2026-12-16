// Built and run against both the real and the simulated seam.
#include "darkstar/platform/Machine.h"
#include "darkstar/platform/Runner.h"
#include "darkstar/testkit/Cores.h"
#include "darkstar/testkit/RunProgram.h"

#include <gtest/gtest.h>

namespace darkstar::platform {
namespace {

struct NoConfig {};

struct ClockReader {
    Clock& clock;
    Program& program;
    int reads_left = 1'000'000;
    int steps = 0;
    Ticks last = 0;
    StepResult step() {
        for (int i = 0; i < 10'000 && reads_left > 0; ++i, --reads_left) {
            const Ticks now = clock.now();
            if (now < last) {
                program.stop(10);
                return {StepResult::Kind::idle, 0};
            }
            last = now;
        }
        ++steps;
        if (reads_left == 0) {
            program.stop(steps >= 100 ? 0 : 11);
        }
        return {StepResult::Kind::worked, 0};
    }
};

std::expected<void, Error> assemble_reader(Machine& machine, Runner& runner, const NoConfig&) {
    runner.emplace<ClockReader>(Placement::off_path, testkit::first_allowed_core(),
                                machine.clock(), runner.program());
    return {};
}

TEST(ClockContract, NeverRunsBackward) {
    EXPECT_EQ(testkit::run_program(assemble_reader, NoConfig{}), 0);
}

}  // namespace
}  // namespace darkstar::platform
