#pragma once

#include "darkstar/platform/CacheLine.h"
#include "darkstar/platform/File.h"

#include <atomic>
#include <cstdint>
#include <thread>
#include <unistd.h>

namespace darkstar::platform {

inline constexpr std::uint64_t failed_bit = 1ULL << 63;

// The step thread writes the first 128 bytes and the flush helper the second so they don't
// false-share. The helper touches the first only to clear directory_fd after its first sync.
struct File::Shared {  // NOLINT(clang-analyzer-optin.performance.Padding)
    int fd = -1;
    int directory_fd = -1;  // the parent directory, until this handle's first sync
    std::atomic<std::uint64_t> requested_length{0};
    // Counts flush requests and wraps harmlessly. int32_t is libc++'s native futex type, so the
    // helper waits on this word itself and a notify wakes only it.
    std::atomic<std::int32_t> requests{0};
    std::atomic<bool> stopping{false};

    // Durable length, top bit once failed
    alignas(no_false_sharing) std::atomic<std::uint64_t> durable_word{0};
    Error error{};  // written before the failed bit is published
    std::thread helper;

    ~Shared() {
        if (helper.joinable()) {
            stopping.store(true, std::memory_order_relaxed);  // published by the release below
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
