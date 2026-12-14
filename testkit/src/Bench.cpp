#include "darkstar/testkit/Bench.h"

#include "darkstar/platform/Clock.h"
#include "darkstar/testkit/Stopwatch.h"

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <pthread.h>
#include <sched.h>
#include <string>
#include <string_view>
#include <vector>

namespace darkstar::testkit {

double ticks_to_ns(std::uint64_t ticks) noexcept {
    return static_cast<double>(ticks) * 1e9 /
           static_cast<double>(platform::measured_ticks_per_second());
}

namespace {

bool parse_number(std::string_view text, std::uint32_t& out) {
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), out);
    return error == std::errc{} && end == text.data() + text.size();
}

}  // namespace

int bench_main(int argc, char** argv, std::span<const Bench> benches) {
    std::string_view name, side;
    std::uint32_t samples = 0;
    std::uint32_t core = 0;
    bool pin = false;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "--list") {
            for (const Bench& b : benches) {
                std::printf("%.*s\n", static_cast<int>(b.name.size()), b.name.data());
            }
            return 0;
        }
        if (i + 1 >= argc) {
            std::fprintf(stderr, "missing value for %s\n", argv[i]);
            return 2;
        }
        const std::string_view value = argv[++i];
        if (arg == "--bench") {
            name = value;
        } else if (arg == "--side") {
            side = value;
        } else if (arg == "--samples" && parse_number(value, samples)) {
        } else if (arg == "--core" && parse_number(value, core)) {
            pin = true;
        } else {
            std::fprintf(stderr, "bad argument %s %s\n", argv[i - 1], argv[i]);
            return 2;
        }
    }
    const auto found = std::find_if(benches.begin(), benches.end(),
                                    [&](const Bench& b) { return b.name == name; });
    if (found == benches.end() || (side != "subject" && side != "control")) {
        std::fprintf(stderr, "usage: --bench <name> --side subject|control [--samples n] [--core c]\n");
        return 2;
    }
    if (pin) {
        cpu_set_t set;
        CPU_ZERO(&set);
        CPU_SET(core, &set);
        if (pthread_setaffinity_np(pthread_self(), sizeof set, &set) != 0) {
            std::fprintf(stderr, "cannot pin to core %u\n", core);
            return 1;
        }
    }
    const Sampler sampler = side == "subject" ? found->subject : found->control;
    std::vector<double> values(samples != 0 ? samples : found->samples);
    sampler(std::span<double>(values.data(), std::min<std::size_t>(values.size(), 100)));  // warm up
    sampler(values);
    std::sort(values.begin(), values.end());
    std::printf("%.*s,%.*s,%.3f,%.3f,%.3f,%zu\n", static_cast<int>(name.size()), name.data(),
                static_cast<int>(side.size()), side.data(), tail_percentile(values, 0.5),
                tail_percentile(values, 0.99), tail_percentile(values, 0.999), values.size());
    return 0;
}

}  // namespace darkstar::testkit
