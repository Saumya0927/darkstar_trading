#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <string_view>
#include <vector>

namespace darkstar::testkit {

// Tells the compiler the bytes at p are read and may change here. Without it, writes that nothing
// reads are dropped and the work being timed disappears
inline void keep(const void* p) noexcept { asm volatile("" : : "r"(p) : "memory"); }

// Fills each slot with one sample, in nanoseconds per operation.
using Sampler = void (*)(std::span<double> samples);

struct Bench {
    std::string_view name;
    Sampler subject;
    Sampler control;  // times the bare operation the subject wraps, as a baseline
    std::uint32_t samples;
};

// Nearest rank percentile p of sorted samples. NaN with fewer than 1 / (1 - p) samples, since the
// tail would then be little more than the maximum.
inline double tail_percentile(const std::vector<double>& sorted, double p) noexcept {
    const auto needed = static_cast<std::size_t>(std::llround(1.0 / (1.0 - p)));
    if (sorted.empty() || sorted.size() < needed) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    const auto rank = static_cast<std::size_t>(std::ceil(p * static_cast<double>(sorted.size())));
    return sorted[rank == 0 ? 0 : rank - 1];
}

// --list, or --bench <name> --side subject|control [--samples n] [--core c].
// Prints name,side,p50,p99,p999,samples with times in ns, and nan for a tail with too few samples.
int bench_main(int argc, char** argv, std::span<const Bench> benches);

}  // namespace darkstar::testkit
