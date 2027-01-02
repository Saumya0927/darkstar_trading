#pragma once

#include "darkstar/platform/Error.h"
#include "darkstar/platform/EventLog.h"
#include "darkstar/platform/Machine.h"
#include "darkstar/platform/Runner.h"
#include "darkstar/platform/SeamObserver.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace darkstar::platform {

namespace detail {
class WorldState;
}

// One direction of a link between two machines.
struct LinkSettings {
    std::int64_t delay_ns;
    std::int64_t jitter_ns;  // each datagram adds a uniform draw from 0 to this
    std::uint32_t loss_ppm;
    std::uint32_t duplicate_ppm;
};

struct WorldConfig {
    std::uint64_t seed;
    std::int64_t run_ns;     // simulated length of the run
    SeamObserver* observer;  // may be null
    EventSink* sink;         // may be null: then only the most recent records are kept
    std::size_t ring_records = 65'536;
    // Each machine's disk size, or 0 to draw 64 to 512 GiB from the seed. Set it small to test a
    // full disk or to cap the host memory a runaway writer can take.
    std::uint64_t disk_bytes = 0;
    // Realtime at the run's start: 09:28:00 New York time on 30 January 2020, the replayed day
    std::int64_t realtime_start_ns = 1'580'394'480LL * 1'000'000'000LL;
};

struct ProgramExit {
    std::string machine;
    std::string program;
    int code;  // -1: still running when the run ended
};

struct RunResult {
    bool passed;
    std::vector<std::string> failures;
    std::int64_t end_ns;
    std::uint64_t steps;
    std::vector<ProgramExit> exits;
};

// Every simulated machine, program and component, on one thread, from one seed.
class World {
public:
    explicit World(const WorldConfig& config);
    World(const World&) = delete;
    World& operator=(const World&) = delete;
    ~World();

    Machine& add_machine(std::string_view name);
    std::uint32_t address(const Machine& machine) const;  // 10.0.0.1 for the first, and so on
    void set_link(const Machine& from, const Machine& to, const LinkSettings& settings);

    // Places a whole file on the machine's disk before the run, replacing any at the same path
    void put_file(const Machine& machine, std::string_view path, std::span<const std::byte> bytes);

    // Starts a program, which stands for a process, by calling assemble on a new Runner. A failed
    // assemble fails the run.
    template <class Config>
    void start(Machine& machine, std::string_view program,
               std::expected<void, Error> (*assemble)(Machine&, Runner&, const Config&),
               const Config& config) {
        Runner& runner = new_program(machine, program);
        if (auto assembled = assemble(machine, runner, config); !assembled) {
            assemble_failed(machine, program, assembled.error());
        }
    }

    void run();
    RunResult result() const;
    std::vector<std::byte> file(const Machine& machine, std::string_view path) const;
    const EventLog& events() const;

    // For the hung step watchdog, which reads them from another thread.
    const std::atomic<std::uint64_t>& step_counter() const noexcept;
    const std::atomic<std::uint32_t>& current_component() const noexcept;
    std::string component_name(std::uint32_t id) const;

private:
    Runner& new_program(Machine& machine, std::string_view name);
    void assemble_failed(const Machine& machine, std::string_view program, const Error& error);

    std::unique_ptr<detail::WorldState> state_;
};

}  // namespace darkstar::platform
