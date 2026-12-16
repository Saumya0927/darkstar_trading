#include "darkstar/testkit/Scenario.h"

#include "darkstar_identity.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace darkstar::testkit {

namespace {

bool parse_number(std::string_view text, std::uint64_t& out) {
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), out);
    return error == std::errc{} && end == text.data() + text.size();
}

// Allocates blocks totalling `bytes`, fills them, frees every other one and keeps the rest, so
// later allocations land at shifted places on dirty memory. Then, for every small size, frees two
// dirty blocks lowest address first, so the next two allocations of that size come back highest
// first, the reverse of a fresh heap: a result that follows the order of two addresses changes.
void shift_heap(std::uint64_t bytes) {
    static std::vector<std::unique_ptr<char[]>> kept;
    std::vector<std::unique_ptr<char[]>> blocks;
    std::uint64_t total = 0;
    for (std::size_t size = 64; total < bytes; size = size >= 4096 ? 64 : size * 2) {
        auto block = std::make_unique<char[]>(size);
        std::memset(block.get(), 0xA5, size);
        blocks.push_back(std::move(block));
        total += size;
    }
    for (std::size_t i = 1; i < blocks.size(); i += 2) {
        kept.push_back(std::move(blocks[i]));
    }
    for (std::size_t size = 16; size <= 1024; size += 16) {
        std::array<std::unique_ptr<char[]>, 3> three;
        for (auto& block : three) {
            block = std::make_unique<char[]>(size);
            std::memset(block.get(), 0xA5, size);
        }
        kept.push_back(std::move(three[1]));
        three[0].reset();
        three[2].reset();
    }
}

int usage() {
    std::fprintf(stderr,
                 "usage: --list | --scenario <name> --seed <n> [--log <path>] [--heap-shift <bytes>] "
                 "[--print-hash]\n");
    return 2;
}

}  // namespace

int scenario_main(int argc, char** argv, std::span<const Scenario> scenarios) {
    std::string_view name;
    std::uint64_t seed = 0;
    std::uint64_t heap_shift = 0;
    bool have_seed = false;
    std::string log_path;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "--list") {
            for (const Scenario& s : scenarios) {
                std::printf("%.*s %d\n", static_cast<int>(s.name.size()), s.name.data(), s.limit_s);
            }
            return 0;
        }
        if (arg == "--print-hash") {
            continue;  // the result line always carries the hash
        }
        if (i + 1 >= argc) {
            return usage();
        }
        const std::string_view value = argv[++i];
        if (arg == "--scenario") {
            name = value;
        } else if (arg == "--seed" && parse_number(value, seed)) {
            have_seed = true;
        } else if (arg == "--log") {
            log_path = value;
        } else if (arg == "--heap-shift" && parse_number(value, heap_shift)) {
        } else {
            return usage();
        }
    }
    const auto found = std::find_if(scenarios.begin(), scenarios.end(),
                                    [&](const Scenario& s) { return s.name == name; });
    if (found == scenarios.end() || !have_seed) {
        return usage();
    }
    std::printf("run scenario=%.*s seed=%" PRIu64 " commit=%s%s preset=%s\n",
                static_cast<int>(name.size()), name.data(), seed, DARKSTAR_COMMIT,
                DARKSTAR_DIRTY ? "+dirty" : "", DARKSTAR_PRESET);
    std::printf("replay: %s --scenario %.*s --seed %" PRIu64 "\n", argv[0],
                static_cast<int>(name.size()), name.data(), seed);
    std::fflush(stdout);
    if (heap_shift > 0) {
        shift_heap(heap_shift);
    }
    const ScenarioResult result = found->run(seed, log_path);
    for (const std::string& failure : result.failures) {
        std::printf("failure: %s\n", failure.c_str());
    }
    for (const auto& [file, hash] : result.file_hashes) {
        std::printf("file %s %016" PRIx64 "\n", file.c_str(), hash);
    }
    std::printf("result=%s hash=%016" PRIx64 "\n", result.passed ? "passed" : "failed", result.log_hash);
    std::fflush(stdout);
    return result.passed ? 0 : 1;
}

}  // namespace darkstar::testkit
