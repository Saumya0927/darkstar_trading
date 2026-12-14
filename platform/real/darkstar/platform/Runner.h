#pragma once

#include "darkstar/platform/Clock.h"
#include "darkstar/platform/Endpoint.h"
#include "darkstar/platform/Program.h"
#include "darkstar/platform/Step.h"

#include <cstdint>
#include <memory>
#include <new>
#include <utility>
#include <vector>

namespace darkstar::platform {

class Machine;

namespace detail {

inline constexpr std::uint64_t nanoseconds_per_second = 1'000'000'000;
// A wait longer than this is cut short and repeated: about 11.6 days.
inline constexpr std::uint64_t longest_wait_ns = 1'000'000ULL * nanoseconds_per_second;

// Nanoseconds from now until the counter reaches wake, rounded up so a wait never ends early,
// computed in 128 bits so a far wake never wraps, and capped at longest_wait_ns.
constexpr std::uint64_t wait_ns(Ticks wake, Ticks now, std::uint64_t ticks_per_second) noexcept {
    if (wake <= now) {
        return 0;
    }
    const unsigned __int128 ns =
        (static_cast<unsigned __int128>(wake - now) * nanoseconds_per_second + ticks_per_second - 1) /
        ticks_per_second;
    return ns > longest_wait_ns ? longest_wait_ns : static_cast<std::uint64_t>(ns);
}

// An off path thread's wait: until a time, data on a registered handle, or the stop event.
class OffPathWait {
public:
    OffPathWait(const Program& program, const Clock& clock, const std::vector<int>& wake_fds);
    OffPathWait(const OffPathWait&) = delete;
    OffPathWait& operator=(const OffPathWait&) = delete;
    ~OffPathWait();
    void wait(StepResult result) noexcept;

private:
    const Clock& clock_;
    int epoll_ = -1;
};

class Slot {
public:
    Slot(Placement placement, int core) : placement(placement), core(core) {}
    Slot(const Slot&) = delete;
    Slot& operator=(const Slot&) = delete;
    virtual ~Slot() = default;
    virtual void run_loop(const Program& program, const Clock& clock) = 0;
    virtual const void* address() const noexcept = 0;

    Placement placement;
    int core;
    std::vector<int> wake_fds;
};

// The loop is instantiated for the component's type, so each step is a direct call.
template <Component C>
class SlotOf final : public Slot {
public:
    template <class... Args>
    SlotOf(Placement placement, int core, Args&&... args)
        : Slot(placement, core), component{std::forward<Args>(args)...} {}

    void run_loop(const Program& program, const Clock& clock) override {
        if (placement == Placement::hot) {
            while (!stopped(program)) {
                component.step();
            }
            return;
        }
        OffPathWait waiter(program, clock, wake_fds);
        while (!stopped(program)) {
            const StepResult result = component.step();
            if (result.kind != StepResult::Kind::worked) {
                waiter.wait(result);
            }
        }
    }

    const void* address() const noexcept override { return &component; }

    // Its own cache lines: two components on different cores never share one (false sharing made
    // a hot pass 4.7 times slower when they did).
    alignas(std::hardware_destructive_interference_size) alignas(C) C component;
};

}  // namespace detail

class Runner {
public:
    explicit Runner(Machine& machine);
    Runner(const Runner&) = delete;
    Runner& operator=(const Runner&) = delete;
    ~Runner();

    template <Component C, class... Args>
    C& emplace(Placement placement, int core, Args&&... args) {  // before run only
        auto slot = std::make_unique<detail::SlotOf<C>>(placement, core, std::forward<Args>(args)...);
        C& component = slot->component;
        slots_.push_back(std::move(slot));
        return component;
    }

    template <Component C>
    void wake_on(C& component, WakeId handle) {  // before run
        register_wake(&component, handle);
    }

    Program& program() noexcept { return program_; }
    [[nodiscard]] int run();  // until stopped; returns the first stop's exit code

private:
    void register_wake(const void* component, WakeId handle);

    Program program_;  // first: it is cache line aligned, so this order pads least
    Machine& machine_;
    std::vector<std::unique_ptr<detail::Slot>> slots_;
};

}  // namespace darkstar::platform
