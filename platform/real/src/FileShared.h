#pragma once

#include "darkstar/platform/File.h"

#include <atomic>
#include <cstdint>
#include <thread>
#include <unistd.h>

namespace darkstar::platform {

inline constexpr std::uint64_t failed_bit = 1ULL << 63;

// What the step thread and the file's flush helper share. The step writes the first cache line;
// the helper writes the second, and on the first only directory_fd, once, after its first sync.
// The padding between the two cache lines is the point.
struct File::Shared {  // NOLINT(clang-analyzer-optin.performance.Padding)
    int fd = -1;
    int directory_fd = -1;  // the parent directory, until this handle's first sync
    std::atomic<std::uint64_t> requested_length{0};
    // Counts flush requests; every request is a sync, even with nothing new appended. int32_t is
    // libc++'s own futex word, so the helper waits on this word itself and a notify wakes only it;
    // other types wait through a table shared by every waiter in the process. Wraps harmlessly.
    std::atomic<std::int32_t> requests{0};
    std::atomic<bool> stopping{false};

    alignas(64) std::atomic<std::uint64_t> durable_word{0};  // durable length; top bit once failed
    Error error{};  // written before the failed bit is published
    std::thread helper;

    ~Shared() {
        if (helper.joinable()) {
            stopping.store(true, std::memory_order_relaxed);
            requests.fetch_add(1, std::memory_order_release);
            requests.notify_one();
            helper.join();
        }
        if (directory_fd >= 0) {
            close(directory_fd);
        }
        if (fd >= 0) {
            close(fd);
        }
    }
};

void run_flush_helper(File::Shared& shared);

}  // namespace darkstar::platform
