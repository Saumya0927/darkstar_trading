// The harness against itself: the null control twice shows no difference, a 10 ns delay shows.
#include "darkstar/testkit/Bench.h"
#include "darkstar/testkit/Stopwatch.h"

#include "darkstar/platform/Clock.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <x86intrin.h>

namespace {

using namespace darkstar::testkit;
constexpr std::uint32_t batch = 1000;

void null_ops(std::span<double> samples) {
    for (double& s : samples) {
        const std::uint64_t start = ticks_start();
        for (std::uint32_t i = 0; i < batch; ++i) {
            asm volatile("" ::: "memory");
        }
        s = ticks_to_ns(ticks_stop() - start) / batch;
    }
}

// A chain of dependent multiplies: each link waits for the one before, so the chain's length
// sets the delay. Calibrated once to 10 ns.
std::uint64_t chain(std::uint64_t x, std::uint32_t links) {
    for (std::uint32_t i = 0; i < links; ++i) {
        x = x * 0x9E3779B97F4A7C15ULL + 1;
        asm volatile("" : "+r"(x));
    }
    return x;
}

std::uint32_t links_for_10ns() {
    static const std::uint32_t links = [] {
        constexpr std::uint32_t probe = 10'000'000;
        const std::uint64_t start = ticks_start();
        volatile std::uint64_t out = chain(1, probe);
        (void)out;
        const double ns_per_link = ticks_to_ns(ticks_stop() - start) / probe;
        return static_cast<std::uint32_t>(std::lround(10.0 / ns_per_link));
    }();
    return links;
}

volatile std::uint64_t sink = 0;

void delayed_ops(std::span<double> samples) {
    const std::uint32_t links = links_for_10ns();
    for (double& s : samples) {
        std::uint64_t x = 1;
        const std::uint64_t start = ticks_start();
        for (std::uint32_t i = 0; i < batch; ++i) {
            x = chain(x, links);
        }
        s = ticks_to_ns(ticks_stop() - start) / batch;
        sink = x;
    }
}

constexpr std::array benches{
    Bench{"null_vs_null", null_ops, null_ops, 2000},
    Bench{"null_vs_10ns", delayed_ops, null_ops, 2000},
};

}  // namespace

int main(int argc, char** argv) { return bench_main(argc, argv, benches); }
