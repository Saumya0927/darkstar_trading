#include "darkstar/core/NumberedSlots_test.h"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <span>

namespace darkstar::core {
namespace {

// Short and on any cores, for CI, where ThreadSanitizer sees a wrong memory order
TEST(RingReal, TwoThreadsKeepEverySlotInOrder) {
    constexpr std::uint64_t total = 20'000;
    std::array<NumberedSlot, 4> slots{};
    Ring<NumberedSlot> ring{std::span(slots)};
    EXPECT_EQ(pass(ring, total, 2), total);
}

}  // namespace
}  // namespace darkstar::core
