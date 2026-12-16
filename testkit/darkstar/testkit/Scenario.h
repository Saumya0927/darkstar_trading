#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace darkstar::testkit {

struct ScenarioResult {
    bool passed;
    std::vector<std::string> failures;
    std::uint64_t log_hash;  // the running hash of the run's event log
    std::vector<std::pair<std::string, std::uint64_t>> file_hashes;  // "machine/path", FNV-1a 64
};

struct Scenario {
    std::string_view name;
    int limit_s;  // wall clock seconds before the seed runner calls a run hung
    ScenarioResult (*run)(std::uint64_t seed, const std::string& log_path);  // "" keeps no log
};

// --list prints "<name> <limit_s>" per scenario.
// --scenario <name> --seed <n> [--log <path>] [--heap-shift <bytes>] [--print-hash] runs one.
// It prints the identity and replay command first, so a crash still shows them, then failures,
// file hashes and result=<passed|failed> hash=<hex>. Exits 0 passed, 1 failed, 2 usage, 3 hung.
int scenario_main(int argc, char** argv, std::span<const Scenario> scenarios);

}  // namespace darkstar::testkit
