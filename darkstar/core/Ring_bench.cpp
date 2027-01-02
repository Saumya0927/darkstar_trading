// A 64 byte slot handed to a thread on the next core, through a ring of the venue's default size
#include "darkstar/core/Ring.h"
#include "darkstar/platform/Machine.h"
#include "darkstar/testkit/Bench.h"
#include "darkstar/testkit/Stopwatch.h"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <immintrin.h>
#include <pthread.h>
#include <sched.h>
#include <span>
#include <thread>

namespace {

using namespace darkstar;
using namespace darkstar::testkit;

struct alignas(64) Slot {
    std::uint64_t number;
    std::uint64_t ticks;
    std::array<std::byte, 48> rest;
};

constexpr std::size_t ring_slots = std::size_t{1} << 20;
constexpr std::uint64_t burst = 200'000;
// Long enough between slots that the reader has gone back to an empty ring, about 2 us
constexpr std::uint64_t gap_ticks = 4'800;

std::span<Slot> slots() {
    static const platform::Memory memory =
        platform::Machine{platform::CorePlan{}}.memory(ring_slots * sizeof(Slot));
    return {reinterpret_cast<Slot*>(memory.bytes().data()), ring_slots};
}

// Starts the reading side on the core after this one. bench.sh pins this process to one core, where
// a new thread would otherwise wait for the writer to stop spinning
template <class Read>
std::thread start_reader(Read read) {
    std::thread reader(read);
    cpu_set_t set;
    CPU_ZERO(&set);
    CPU_SET(static_cast<std::size_t>(sched_getcpu() + 1), &set);
    if (pthread_setaffinity_np(reader.native_handle(), sizeof set, &set) != 0) {
        std::fputs("the ring benchmarks need the core after the one they are given\n", stderr);
        std::abort();
    }
    return reader;
}

void wait_between() {
    const std::uint64_t until = ticks_start() + gap_ticks;
    while (ticks_start() < until) {
        _mm_pause();
    }
}

// Nanoseconds a slot when the writer never stops, from the first push to the last slot read
void ring_burst(std::span<double> samples) {
    core::Ring<Slot> ring{slots()};
    const std::uint64_t total = samples.size() * burst;
    std::atomic<std::uint64_t> bursts_read{0};
    std::thread reader = start_reader([&] {
        std::uint64_t sum = 0;
        for (std::uint64_t read = 0; read < total;) {
            if (const Slot* const slot = ring.front()) {
                sum += slot->number;
                ring.pop();
                if (++read % burst == 0) {
                    bursts_read.store(read / burst, std::memory_order_release);
                }
            }
        }
        keep(&sum);
    });
    Slot slot{};
    std::uint64_t done = 0;
    for (double& sample : samples) {
        const std::uint64_t start = ticks_start();
        for (std::uint64_t i = 0; i < burst; ++i) {
            slot.number = i;
            while (!ring.push(slot)) {
                _mm_pause();
            }
        }
        ++done;
        while (bursts_read.load(std::memory_order_acquire) != done) {
            _mm_pause();
        }
        sample = ticks_to_ns(ticks_stop() - start) / static_cast<double>(burst);
    }
    reader.join();
}

// The same slots copied into the same memory and read back by one thread
void one_thread_burst(std::span<double> samples) {
    const std::span<Slot> memory = slots();
    Slot slot{};
    std::size_t at = 0;
    for (double& sample : samples) {
        std::uint64_t sum = 0;
        const std::uint64_t start = ticks_start();
        for (std::uint64_t i = 0; i < burst; ++i) {
            slot.number = i;
            Slot& place = memory[at++ & (ring_slots - 1)];
            place = slot;
            keep(&place);
            sum += place.number;
        }
        keep(&sum);
        sample = ticks_to_ns(ticks_stop() - start) / static_cast<double>(burst);
    }
}

// From just before push to the reader holding the slot, one slot at a time
void ring_alone(std::span<double> samples) {
    core::Ring<Slot> ring{slots()};
    std::thread reader = start_reader([&] {
        for (std::size_t read = 0; read < samples.size();) {
            if (const Slot* const slot = ring.front()) {
                // Read first, so the slot's own trip between the cores is timed too
                const std::uint64_t pushed = slot->ticks;
                samples[read++] = ticks_to_ns(ticks_stop() - pushed);
                ring.pop();
            }
        }
    });
    for (std::size_t i = 0; i < samples.size(); ++i) {
        wait_between();
        Slot slot{};
        slot.ticks = ticks_start();
        while (!ring.push(slot)) {
            _mm_pause();
        }
    }
    reader.join();
}

// The least any hand over costs: one atomic value written here and read on the other core
void one_value_alone(std::span<double> samples) {
    alignas(platform::no_false_sharing) std::atomic<std::uint64_t> value{0};
    // The next value waits for this one to be read, since it would overwrite it
    alignas(platform::no_false_sharing) std::atomic<std::size_t> read{0};
    std::thread reader = start_reader([&] {
        std::uint64_t last = 0;
        for (double& sample : samples) {
            std::uint64_t now = last;
            while (now == last) {
                now = value.load(std::memory_order_acquire);
            }
            sample = ticks_to_ns(ticks_stop() - now);
            last = now;
            read.fetch_add(1, std::memory_order_release);
        }
    });
    for (std::size_t i = 0; i < samples.size(); ++i) {
        while (read.load(std::memory_order_acquire) != i) {
            _mm_pause();
        }
        wait_between();
        value.store(ticks_start(), std::memory_order_release);
    }
    reader.join();
}

constexpr Bench benches[] = {
    {"ring_burst", ring_burst, one_thread_burst, 200},
    {"ring_alone", ring_alone, one_value_alone, 20'000},
};

}  // namespace

int main(int argc, char** argv) { return bench_main(argc, argv, benches); }
