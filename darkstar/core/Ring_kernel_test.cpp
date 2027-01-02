// Two threads on two cores of their own. DARKSTAR_LONG=1 passes a billion slots instead of ten
// million, and is for running this program itself, since ctest stops a test after 300 s
#include "darkstar/core/NumberedSlots_test.h"
#include "darkstar/testkit/Cores.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>
#include <vector>

namespace darkstar::core {
namespace {

std::uint64_t slots_to_pass() {
    const char* const wanted = std::getenv("DARKSTAR_LONG");  // NOLINT(concurrency-mt-unsafe): one thread
    return wanted != nullptr ? 1'000'000'000 : 10'000'000;
}

void expect_all_arrive(std::size_t slot_count, std::uint64_t total, std::size_t look) {
    const int writer_core = testkit::first_allowed_core();
    const int reader_core = testkit::other_allowed_core(writer_core);
    if (reader_core < 0) {
        GTEST_SKIP() << "needs two cores";
    }
    std::vector<NumberedSlot> slots(slot_count);
    Ring<NumberedSlot> ring{std::span(slots)};
    EXPECT_EQ(pass(ring, total, look, writer_core, reader_core), total);
}

TEST(RingKernel, TwoThreadsKeepEverySlotInOrder) { expect_all_arrive(1'024, slots_to_pass(), 16); }

// Nearly always full or empty, where both threads meet at the same slots
TEST(RingKernel, ATinyRingKeepsEverySlotInOrder) { expect_all_arrive(2, slots_to_pass() / 10, 1); }

}  // namespace
}  // namespace darkstar::core
