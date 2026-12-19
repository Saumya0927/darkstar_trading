#pragma once

#include "darkstar/platform/CacheLine.h"

#include <atomic>

namespace darkstar::platform {

class Program;

namespace detail {
bool stopped(const Program& program) noexcept;
int stop_event(const Program& program) noexcept;
}  // namespace detail

// Lets any component stop the runner. Hot threads poll it each pass so it gets lines of its own
class alignas(no_false_sharing) Program {
public:
    Program(const Program&) = delete;
    Program& operator=(const Program&) = delete;
    ~Program();

    void stop(int exit_code) noexcept;  // 0 to 255, from any thread. The first call's code wins.

private:
    friend class Runner;
    friend bool detail::stopped(const Program& program) noexcept;
    friend bool stopped_for_main(const Program& program) noexcept;
    friend int detail::stop_event(const Program& program) noexcept;
    Program();

    std::atomic<bool> stopped_{false};
    std::atomic<int> exit_code_{-1};  // -1 until the first stop
    int stop_event_ = -1;             // an eventfd every sleeping thread waits on
};

static_assert(std::atomic<bool>::is_always_lock_free && std::atomic<int>::is_always_lock_free);

// Inline so the hot loop's check is one relaxed load and a predictable branch.
inline bool detail::stopped(const Program& program) noexcept {
    return program.stopped_.load(std::memory_order_relaxed);
}

// Acquire pairs with the release in stop(), so the main thread then sees the exit code.
inline bool stopped_for_main(const Program& program) noexcept {
    return program.stopped_.load(std::memory_order_acquire);
}

}  // namespace darkstar::platform
