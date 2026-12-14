#pragma once

#include <atomic>

namespace darkstar::platform {

class Program;

namespace detail {
bool stopped(const Program& program) noexcept;
int stop_event(const Program& program) noexcept;
}  // namespace detail

// Ends the program it belongs to. Every hot thread reads its stop flag on every pass, so it keeps
// a cache line of its own.
class alignas(64) Program {
public:
    Program(const Program&) = delete;
    Program& operator=(const Program&) = delete;
    ~Program();

    void stop(int exit_code) noexcept;  // 0 to 255; the first stop decides the exit code

private:
    friend class Runner;
    friend bool detail::stopped(const Program& program) noexcept;
    friend bool stopped_for_main(const Program& program) noexcept;
    friend int detail::stop_event(const Program& program) noexcept;
    Program();

    std::atomic<bool> stopped_{false};
    std::atomic<int> exit_code_{-1};  // -1: no stop yet
    int stop_event_ = -1;             // an eventfd every sleeping thread waits on
};

static_assert(std::atomic<bool>::is_always_lock_free && std::atomic<int>::is_always_lock_free);

// Inline: the hot loop's check is one relaxed load and one predictable branch.
inline bool detail::stopped(const Program& program) noexcept {
    return program.stopped_.load(std::memory_order_relaxed);
}

// The main thread's view: acquire, so a stop from any thread brings its exit code with it.
inline bool stopped_for_main(const Program& program) noexcept {
    return program.stopped_.load(std::memory_order_acquire);
}

}  // namespace darkstar::platform
