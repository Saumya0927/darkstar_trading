// Fake scenarios for the seed runner tests. Each fakes one outcome without running a simulation.
#include "darkstar/testkit/Scenario.h"

#include <array>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <thread>

namespace {

using darkstar::testkit::Scenario;
using darkstar::testkit::ScenarioResult;

ScenarioResult pass(std::uint64_t seed, const std::string&) { return {true, {}, seed * 31, {}}; }

ScenarioResult fail(std::uint64_t seed, const std::string& log) {
    if (!log.empty()) {
        std::ofstream(log, std::ios::binary).write(std::string(64, '\0').data(), 64);  // two records
    }
    return {false, {"planted failure"}, seed, {}};
}

[[noreturn]] ScenarioResult crash(std::uint64_t, const std::string&) { std::abort(); }

// Fails the first run and passes the next, using a marker file.
ScenarioResult flaky(std::uint64_t seed, const std::string& log) {
    const char* dir = std::getenv("DARKSTAR_FAKE_DIR");  // NOLINT(concurrency-mt-unsafe): one thread
    const std::filesystem::path marker = std::filesystem::path(dir != nullptr ? dir : ".") / "flaky-marker";
    if (!std::filesystem::exists(marker)) {
        std::ofstream(marker).put('x');
        return fail(seed, log);
    }
    return pass(seed, log);
}

// Fails both times, with a different hash the second time.
ScenarioResult hash_drift(std::uint64_t seed, const std::string& log) {
    const char* dir = std::getenv("DARKSTAR_FAKE_DIR");  // NOLINT(concurrency-mt-unsafe): one thread
    const std::filesystem::path marker = std::filesystem::path(dir != nullptr ? dir : ".") / "drift-marker";
    const bool second = std::filesystem::exists(marker);
    std::ofstream(marker).put('x');
    ScenarioResult result = fail(seed, log);
    result.log_hash = second ? 2 : 1;
    return result;
}

// Takes 1.5 s when writing a log, past its 1 s limit but within a confirming run's 3 s.
ScenarioResult slow_confirm(std::uint64_t seed, const std::string& log) {
    if (!log.empty()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1500));
    }
    return fail(seed, log);
}

// Exits 3, as the hung step watchdog does.
[[noreturn]] ScenarioResult watchdog(std::uint64_t, const std::string&) { std::_Exit(3); }

ScenarioResult slow_fail(std::uint64_t seed, const std::string& log) {
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    return fail(seed, log);
}

ScenarioResult hang(std::uint64_t seed, const std::string& log) {
    std::this_thread::sleep_for(std::chrono::seconds(60));
    return pass(seed, log);
}

constexpr std::array<Scenario, 9> scenarios{{
    {"pass", 30, pass},
    {"fail", 30, fail},
    {"slow_fail", 30, slow_fail},
    {"crash", 30, crash},
    {"flaky", 30, flaky},
    {"hash_drift", 30, hash_drift},
    {"watchdog", 30, watchdog},
    {"slow_confirm", 1, slow_confirm},
    {"hang", 2, hang},
}};

}  // namespace

int main(int argc, char** argv) { return darkstar::testkit::scenario_main(argc, argv, scenarios); }
