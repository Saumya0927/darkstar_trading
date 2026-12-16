#include "darkstar/platform/Machine.h"
#include "darkstar/platform/World.h"
#include "darkstar/sample/Config.h"
#include "darkstar/sample/Messages.h"
#include "darkstar/sample/Ping.h"
#include "darkstar/sample/Pong.h"
#include "darkstar/testkit/RunWorld.h"
#include "darkstar/testkit/Seed.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <span>
#include <vector>

namespace darkstar::tests {
namespace {

constexpr std::int64_t us = 1'000;
constexpr std::int64_t second = 1'000'000'000;

// With 50 us links both ways, a ping the step contract wakes for its answer records about 100 us; one
// that waited for its next send would record about 10 ms. Ticks are converted at the nominal rate,
// and a seed may run a machine's counter at 1/1.378 to 1.378 of it, so the median's bounds are
// [100 us, 200 us] widened by that factor. Freezes make a bound on every record unsafe.
TEST(StepContract, PingRecordsTheRealRoundTrip) {
    platform::World world(platform::WorldConfig{testkit::seed(), 15 * second, nullptr, nullptr});
    platform::Machine& m1 = world.add_machine("m1");
    platform::Machine& m2 = world.add_machine("m2");
    const platform::LinkSettings link{.delay_ns = 50 * us, .jitter_ns = 0, .loss_ppm = 0, .duplicate_ppm = 0};
    world.set_link(m1, m2, link);
    world.set_link(m2, m1, link);
    const platform::Endpoint pong_at{.address = world.address(m2), .port = 9001};
    world.start(m2, "pong", sample::assemble_pong, sample::PongConfig{.local = pong_at, .core = 1});
    world.start(m1, "ping", sample::assemble_ping,
                sample::PingConfig{.local = {.address = world.address(m1), .port = 9000}, .pong = pong_at,
                                   .count = 1000, .path = "pings.bin", .core = 1});
    const platform::RunResult run = testkit::run_world(world);
    ASSERT_TRUE(run.passed);

    const auto bytes = world.file(m1, "pings.bin");
    std::vector<double> round_trip_us;
    round_trip_us.reserve(bytes.size() / sample::record_bytes);
    const auto ticks_per_us = static_cast<double>(m1.clock().ticks_per_second()) / 1e6;
    for (std::size_t at = 0; at + sample::record_bytes <= bytes.size(); at += sample::record_bytes) {
        if (const auto record = sample::decode_record(std::span(bytes).subspan(at, sample::record_bytes))) {
            round_trip_us.push_back(static_cast<double>(record->arrived - record->sent) / ticks_per_us);
        }
    }
    ASSERT_EQ(round_trip_us.size(), 1000U);
    std::ranges::sort(round_trip_us);
    const double median = round_trip_us[round_trip_us.size() / 2];
    EXPECT_GE(median, 100.0 / 1.378);
    EXPECT_LE(median, 200.0 * 1.378);
    EXPECT_LT(round_trip_us[round_trip_us.size() * 99 / 100], 1000.0);
}

}  // namespace
}  // namespace darkstar::tests
