#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <string_view>
#include <vector>

namespace darkstar::testkit {

// One side of a comparison fills every slot with one sample, in nanoseconds per operation.
using Sampler = void (*)(std::span<double> samples);

struct Bench {
    std::string_view name;
    Sampler subject;
    Sampler control;  // the null control: the bare operation the subject wraps
    std::uint32_t samples;
};

// The nearest rank percentile p of sorted samples, or NaN when there are fewer than 1 / (1 - p) of
// them: with fewer, a p99.9 would only be the maximum or close to it.
inline double tail_percentile(const std::vector<double>& sorted, double p) noexcept {
    const auto needed = static_cast<std::size_t>(std::llround(1.0 / (1.0 - p)));
    if (sorted.empty() || sorted.size() < needed) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    const auto rank = static_cast<std::size_t>(std::ceil(p * static_cast<double>(sorted.size())));
    return sorted[rank == 0 ? 0 : rank - 1];
}

// --list, or --bench <name> --side subject|control [--samples n] [--core c]:
// prints one line, name,side,p50,p99,p999,samples (nanoseconds); a tail without enough samples
// is nan.
int bench_main(int argc, char** argv, std::span<const Bench> benches);

}  // namespace darkstar::testkit
