// A separate program, because it replaces the global operator new
#include "darkstar/platform/Machine.h"
#include "darkstar/platform/Runner.h"
#include "darkstar/sample/Messages.h"
#include "darkstar/sample/Ping.h"
#include "darkstar/sample/Pong.h"
#include "darkstar/testkit/Cores.h"
#include "darkstar/testkit/ScratchDir.h"

#include <gtest/gtest.h>

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <new>
#include <utility>

namespace {

std::atomic<bool> counting{false};
std::atomic<int> allocations{0};

void* allocate(std::size_t size, std::size_t alignment) {
    if (counting.load(std::memory_order_relaxed)) {
        allocations.fetch_add(1, std::memory_order_relaxed);
    }
    const std::size_t rounded = (size + alignment - 1) / alignment * alignment;
    if (void* p = std::aligned_alloc(alignment, rounded == 0 ? alignment : rounded)) {
        return p;
    }
    throw std::bad_alloc();
}

// Counts every allocation made while it lives
class Counter {
public:
    Counter() {
        allocations.store(0);
        counting.store(true);
    }
    Counter(const Counter&) = delete;
    Counter& operator=(const Counter&) = delete;
    ~Counter() { counting.store(false); }
    static int seen() { return allocations.load(); }
};

}  // namespace

void* operator new(std::size_t size) { return allocate(size, alignof(std::max_align_t)); }
void* operator new(std::size_t size, std::align_val_t alignment) {
    return allocate(size, static_cast<std::size_t>(alignment));
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete(void* p, std::align_val_t) noexcept { std::free(p); }
void operator delete(void* p, std::size_t, std::align_val_t) noexcept { std::free(p); }

namespace darkstar {
namespace {

constexpr platform::Endpoint any_loopback_port{.address = 0x7F000001, .port = 0};

// An explicit call, because the optimizer may remove a new expression whose result goes unused
TEST(HotPathAlloc, CounterSeesAnAllocation) {
    int seen = 0;
    {
        const Counter counter;
        ::operator delete(::operator new(16));
        seen = Counter::seen();
    }
    EXPECT_EQ(seen, 1);
}

TEST(HotPathAlloc, SeamCallsDoNotAllocate) {
    const testkit::ScratchDir dir("darkstar-hotpath");
    platform::Machine machine{platform::CorePlan{}};
    auto connected = machine.udp(any_loopback_port);
    auto other = machine.udp(any_loopback_port);
    auto file = machine.open_file(dir.file("seam.bin"), true);
    ASSERT_TRUE(connected && other && file);
    ASSERT_TRUE(connected->connect(other->local()));
    const platform::Endpoint back = connected->local();
    const std::array<std::byte, 64> payload{};
    std::array<std::array<std::byte, 64>, 8> storage{};
    std::array<platform::Datagram, 8> slots{};
    const auto round = [&] {
        static_cast<void>(connected->send(payload));
        static_cast<void>(other->send(back, payload));
        for (platform::UdpSocket* socket : {&*other, &*connected}) {
            for (std::size_t i = 0; i < slots.size(); ++i) {
                slots[i].buffer = storage[i];
            }
            static_cast<void>(socket->receive_batch(slots));
        }
        static_cast<void>(machine.clock().now());
        static_cast<void>(file->append(payload));
        file->start_flush();
        static_cast<void>(file->durable());
    };
    round();
    int seen = 0;
    {
        const Counter counter;
        for (int i = 0; i < 1000; ++i) {
            round();
        }
        seen = Counter::seen();
    }
    EXPECT_EQ(seen, 0);
}

// Both stepped by hand on this thread, until ping has sent every ping and stopped the program
TEST(HotPathAlloc, PingAndPongStepsDoNotAllocate) {
    constexpr std::uint64_t pings = 30;
    const testkit::ScratchDir dir("darkstar-hotpath");
    const std::string path = dir.file("pings.bin");
    platform::Machine machine{platform::CorePlan{.off_path = {testkit::first_allowed_core()}}};
    platform::Runner runner{machine};
    auto ping_socket = machine.udp(any_loopback_port);
    auto pong_socket = machine.udp(any_loopback_port);
    auto file = machine.open_file(path, true);
    ASSERT_TRUE(ping_socket && pong_socket && file);
    ASSERT_TRUE(ping_socket->connect(pong_socket->local()));
    sample::Pong pong(runner.program(), std::move(*pong_socket));
    sample::Ping ping(machine.clock(), runner.program(), std::move(*ping_socket), std::move(*file),
                      pings);
    static_cast<void>(ping.step());
    static_cast<void>(pong.step());
    const auto give_up = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    bool finished = false;
    int seen = 0;
    {
        const Counter counter;
        while (!finished && std::chrono::steady_clock::now() < give_up) {
            static_cast<void>(ping.step());
            static_cast<void>(pong.step());
            finished = platform::detail::stopped(runner.program());
        }
        seen = Counter::seen();
    }
    ASSERT_TRUE(finished);
    EXPECT_EQ(std::filesystem::file_size(path), pings * sample::record_bytes);
    EXPECT_EQ(seen, 0);
}

}  // namespace
}  // namespace darkstar
