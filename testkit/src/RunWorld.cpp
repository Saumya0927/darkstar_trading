#include "darkstar/testkit/RunWorld.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cerrno>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <mutex>
#include <new>
#include <sys/mman.h>
#include <thread>
#include <unistd.h>

namespace darkstar::testkit {

platform::RunResult run_world(platform::World& world) {
    std::mutex mutex;
    std::condition_variable finished;
    bool done = false;
    std::thread watchdog([&] {
        using clock = std::chrono::steady_clock;
        std::uint64_t last = world.step_counter().load(std::memory_order_acquire);
        auto since = clock::now();
        std::unique_lock lock(mutex);
        // Wakes every 50 ms to sample progress, and at once when the run ends.
        while (!finished.wait_for(lock, std::chrono::milliseconds(50), [&] { return done; })) {
            const std::uint64_t now = world.step_counter().load(std::memory_order_acquire);
            if (now != last) {
                last = now;
                since = clock::now();
            } else if (clock::now() - since > std::chrono::seconds(10)) {
                const std::uint32_t id = world.current_component().load(std::memory_order_acquire);
                std::fprintf(stderr, "hung step: %s\n", world.component_name(id).c_str());
                std::fflush(stderr);
                _exit(3);
            }
        }
    });
    // Ends the watchdog however the run ends, so an exception from it reaches the caller instead
    // of std::terminate for a thread still joinable.
    struct StopWatchdog {
        std::mutex& mutex;
        std::condition_variable& finished;
        bool& done;
        std::thread& watchdog;
        ~StopWatchdog() {
            {
                const std::lock_guard lock(mutex);
                done = true;
            }
            finished.notify_one();
            watchdog.join();
        }
    };
    {
        const StopWatchdog stop{mutex, finished, done, watchdog};
        world.run();
    }
    return world.result();
}

namespace {

constexpr std::array<char, 8> log_magic{'D', 'S', 'E', 'V', 'L', 'O', 'G', '1'};
constexpr std::size_t header_size = 32;  // magic, slots, records written, margin
constexpr std::size_t record_size = 32;
constexpr std::uint64_t reserve_step = 32'768;  // records: 1 MiB of file at a time
// The count is stored after every `margin` records, so a process killed while copying has
// overwritten at most the `margin` oldest slots the count covers, which the reader skips.
constexpr std::uint64_t margin = 64;
static_assert(margin > 0, "a copy of no records never advances");

std::size_t slot_offset(std::uint64_t slot) noexcept { return header_size + slot * record_size; }

}  // namespace

FileSink::FileSink(const std::string& path, std::uint64_t keep_records)
    : slots_(std::max<std::uint64_t>(keep_records, 1) + margin), path_(path) {
    fd_ = open(path.c_str(), O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    map_size_ = slot_offset(slots_);
    void* map = fd_ < 0 ? MAP_FAILED : mmap(nullptr, map_size_, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, 0);
    if (map == MAP_FAILED) {
        std::fprintf(stderr, "cannot write the event log to %s: %s\n", path.c_str(), strerrordesc_np(errno));
        std::abort();
    }
    map_ = static_cast<std::byte*>(map);
    if (reserve(std::min(slots_, reserve_step))) {
        std::memcpy(map_, log_magic.data(), log_magic.size());
        std::memcpy(map_ + 8, &slots_, sizeof slots_);
        std::memcpy(map_ + 24, &margin, sizeof margin);
        count_ = new (map_ + 16) std::uint64_t{0};
    }
}

FileSink::~FileSink() {
    munmap(map_, map_size_);
    // A log that never filled its ring ends at its last record.
    if (written_ < slots_ && ftruncate(fd_, static_cast<off_t>(slot_offset(written_))) != 0 && !failed_) {
        report("trim", errno);
    }
    if (close(fd_) != 0 && !failed_) {
        report("close", errno);
    }
}

// Disk space is taken before the pages are touched: a write fault on a full disk would kill the
// process with SIGBUS instead of failing.
bool FileSink::reserve(std::uint64_t slots) noexcept {
    const int code = posix_fallocate(fd_, 0, static_cast<off_t>(slot_offset(slots)));
    if (code != 0) {
        report("grow", code);
        return false;
    }
    reserved_ = slots;
    return true;
}

// A log that silently stops short would look complete to whoever replays it.
void FileSink::report(const char* what, int code) noexcept {
    failed_ = true;
    std::fprintf(stderr, "event log %s: cannot %s, the log is incomplete: %s\n", path_.c_str(), what,
                 strerrordesc_np(code));
}

void FileSink::write(std::span<const platform::EventRecord> records) {
    while (!failed_ && !records.empty()) {
        const std::size_t n = std::min<std::size_t>(records.size(), margin);
        for (const platform::EventRecord& record : records.first(n)) {
            if (next_slot_ == reserved_ && !reserve(std::min(slots_, reserved_ + reserve_step))) {
                break;
            }
            const auto bytes = platform::to_bytes(record);
            std::memcpy(map_ + slot_offset(next_slot_), bytes.data(), bytes.size());
            ++written_;
            next_slot_ = next_slot_ + 1 == slots_ ? 0 : next_slot_ + 1;
        }
        // Release: the compiler keeps the copies above before the count that covers them.
        std::atomic_ref<std::uint64_t>(*count_).store(written_, std::memory_order_release);
        records = records.subspan(n);
    }
}

std::expected<std::vector<platform::EventRecord>, std::string> read_event_log(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::array<std::byte, header_size> header{};
    if (!in.read(reinterpret_cast<char*>(header.data()), header.size())) {
        return std::unexpected(path + ": missing or shorter than a header");
    }
    std::uint64_t slots = 0;
    std::uint64_t written = 0;
    std::uint64_t skipped = 0;
    std::memcpy(&slots, header.data() + 8, sizeof slots);
    std::memcpy(&written, header.data() + 16, sizeof written);
    std::memcpy(&skipped, header.data() + 24, sizeof skipped);
    if (std::memcmp(header.data(), log_magic.data(), log_magic.size()) != 0 || slots <= skipped) {
        return std::unexpected(path + ": not an event log");
    }
    const std::uint64_t kept = std::min(written, slots - skipped);
    std::vector<std::byte> ring(std::min(written, slots) * record_size);
    if (!in.read(reinterpret_cast<char*>(ring.data()), static_cast<std::streamsize>(ring.size()))) {
        return std::unexpected(path + ": shorter than its header says");
    }
    std::vector<platform::EventRecord> out;
    out.reserve(kept);
    for (std::uint64_t i = 0; i < kept; ++i) {
        const std::uint64_t slot = (written - kept + i) % slots;
        out.push_back(platform::from_bytes(std::span<const std::byte, record_size>(ring.data() + slot * record_size,
                                                                                  record_size)));
    }
    return out;
}

}  // namespace darkstar::testkit
