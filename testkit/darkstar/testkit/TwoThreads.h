#pragma once

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <immintrin.h>
#include <pthread.h>
#include <sched.h>
#include <thread>

namespace darkstar::testkit {

// Waits between tries, yielding now and then in case both threads share a core. Gives up after
// 10 s without progress or once the other side has failed
class Patience {
public:
    explicit Patience(std::atomic<bool>& failed) : failed_(failed) {}
    void moved() noexcept { tries_ = 0; }
    [[nodiscard]] bool wait() {
        _mm_pause();
        if (tries_ % 64 == 63) {
            std::this_thread::yield();
        }
        if (tries_++ == 0) {
            since_ = std::chrono::steady_clock::now();
        } else if (tries_ % 65'536 == 0 &&
                   std::chrono::steady_clock::now() - since_ > std::chrono::seconds(10)) {
            failed_ = true;
        }
        return !failed_.load(std::memory_order_relaxed);
    }

private:
    std::atomic<bool>& failed_;
    std::uint64_t tries_ = 0;
    std::chrono::steady_clock::time_point since_;
};

inline constexpr int any_core = -1;

inline void run_on(int core) {
    if (core == any_core) {
        return;
    }
    cpu_set_t set;
    CPU_ZERO(&set);
    CPU_SET(static_cast<std::size_t>(core), &set);
    ASSERT_EQ(pthread_setaffinity_np(pthread_self(), sizeof set, &set), 0);
}

// Runs each function on a thread of its own and returns when both have finished
template <class First, class Second>
void run_two_threads(First first, Second second, int first_core = any_core, int second_core = any_core) {
    std::thread other([&] {
        run_on(second_core);
        second();
    });
    std::thread one([&] {
        run_on(first_core);
        first();
    });
    one.join();
    other.join();
}

}  // namespace darkstar::testkit
