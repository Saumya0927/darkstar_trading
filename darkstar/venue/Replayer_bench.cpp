// The venue's own work for a message of the real day: decode it, change the book, and encode what
// the book says into the published ring. The control copies the same slots from ring to ring
#include "darkstar/platform/Machine.h"
#include "darkstar/testkit/Bench.h"
#include "darkstar/testkit/Stopwatch.h"
#include "darkstar/venue/DayClock.h"
#include "darkstar/venue/DayFile_test.h"
#include "darkstar/venue/Outbox.h"
#include "darkstar/venue/Replayer.h"
#include "darkstar/venue/Slots.h"

#include <dhft/Market.h>

#include <array>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <span>
#include <utility>

namespace {

using namespace darkstar;
using namespace darkstar::testkit;
using namespace darkstar::venue;

// The venue's default ring, filled before each sample and emptied after it
constexpr std::size_t ring_slots = std::size_t{1} << 20;
// Enough of the day's first messages to fill the books before the first sample
constexpr std::size_t warm_rings = 20;
constexpr dhft::MarketLimits limits{.orders = std::size_t{1} << 21,
                                    .levels = std::size_t{1} << 20};

[[noreturn]] void fail(const char* what) {
    std::fprintf(stderr, "%s\n", what);
    std::abort();
}

// The rings and the day, on the huge pages the venue uses
class Day {
public:
    void fill() {
        while (ring.has_room(1)) {
            const auto message = file_.next();
            if (!message || !ring.push(*message)) {
                fail("the day file is too short for these samples");
            }
        }
    }
    void empty_published() {
        while (published.front() != nullptr) {
            published.pop();
        }
    }

private:
    static DayFile open(const platform::Machine& machine) {
        auto file = machine.open_input(DayFile::path());
        if (!file) {
            fail("no day file to benchmark on");
        }
        return DayFile(std::move(*file));
    }
    template <class Slot>
    static std::span<Slot> slots(const platform::Memory& memory) {
        return {reinterpret_cast<Slot*>(memory.bytes().data()), ring_slots};
    }

public:
    platform::Machine machine{platform::CorePlan{}};

private:
    platform::Memory day_memory_ = machine.memory(ring_slots * sizeof(DaySlot));
    platform::Memory published_memory_ = machine.memory(ring_slots * sizeof(PublishedSlot));
    DayFile file_ = open(machine);

public:
    DayRing ring{slots<DaySlot>(day_memory_)};
    PublishedRing published{slots<PublishedSlot>(published_memory_)};
};

void replay(std::span<double> samples) {
    Day day;
    const platform::Memory books = day.machine.memory(dhft::Market::bytes_needed(limits));
    dhft::Market market(limits, books.bytes());
    const std::array<PublishedRing*, 1> rings{&day.published};
    Outbox outbox(Routes{}, rings);
    DayClock clock(Pace::full, {}, 1'000'000'000);
    clock.begin_window(0);
    Replayer replayer(market, clock, outbox);
    const auto one_ring = [&] {
        day.fill();
        const std::uint64_t start = ticks_start();
        const std::size_t played = replayer.play(day.ring, start, ring_slots);
        const double nanos = ticks_to_ns(ticks_stop() - start);
        day.empty_published();
        return nanos / static_cast<double>(played);
    };
    for (std::size_t i = 0; i < warm_rings; ++i) {
        one_ring();
    }
    for (double& sample : samples) {
        sample = one_ring();
    }
}

void copy(std::span<double> samples) {
    Day day;
    for (double& sample : samples) {
        day.fill();
        const std::uint64_t start = ticks_start();
        while (const DaySlot* const slot = day.ring.front()) {
            if (!day.published.push(
                    {.message = slot->message, .length = slot->length, .made = start})) {
                fail("the published ring is full");
            }
            day.ring.pop();
        }
        sample = ticks_to_ns(ticks_stop() - start) / static_cast<double>(ring_slots);
        day.empty_published();
    }
}

constexpr Bench benches[] = {{"replay", replay, copy, 8}};

}  // namespace

int main(int argc, char** argv) { return bench_main(argc, argv, benches); }
