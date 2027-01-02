#include "darkstar/core/Ring.h"

#include "darkstar/testkit/Generators.h"
#include "darkstar/testkit/Property.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <span>
#include <type_traits>
#include <vector>

namespace darkstar::core {
namespace {

using Numbers = Ring<std::uint64_t, 8>;

static_assert(!std::is_copy_constructible_v<Numbers> && !std::is_move_constructible_v<Numbers>);
// The writer's line, the reader's line and the slots
static_assert(sizeof(Numbers) == 3 * platform::no_false_sharing);

std::optional<std::uint64_t> value(const std::uint64_t* slot) {
    return slot == nullptr ? std::nullopt : std::optional(*slot);
}

// Reads the front and frees it
template <class R>
std::optional<std::uint64_t> take(R& ring) {
    const auto front = value(ring.front());
    if (front) {
        ring.pop();
    }
    return front;
}

TEST(Ring, EmptyGivesNothing) {
    Numbers ring;
    EXPECT_EQ(ring.capacity(), 8U);
    EXPECT_EQ(ring.front(), nullptr);
    EXPECT_EQ(ring.ahead(0), nullptr);
    EXPECT_EQ(ring.ahead(7), nullptr);
    EXPECT_TRUE(ring.has_room(8));
    EXPECT_FALSE(ring.has_room(9));
}

TEST(Ring, GivesBackWhatWasPushed) {
    Numbers ring;
    ASSERT_TRUE(ring.push(41));
    ASSERT_TRUE(ring.push(42));
    EXPECT_TRUE(ring.has_room(6));
    EXPECT_FALSE(ring.has_room(7));
    EXPECT_EQ(value(ring.front()), 41U);
    EXPECT_EQ(value(ring.front()), 41U) << "the front stays until pop";
    ring.pop();
    EXPECT_EQ(value(ring.front()), 42U);
    ring.pop();
    EXPECT_EQ(ring.front(), nullptr);
    EXPECT_TRUE(ring.has_room(8));
}

TEST(Ring, FullRefuses) {
    Numbers ring;
    for (std::uint64_t i = 0; i < 8; ++i) {
        ASSERT_TRUE(ring.push(i)) << i;
    }
    EXPECT_TRUE(ring.has_room(0));
    EXPECT_FALSE(ring.has_room(1));
    EXPECT_FALSE(ring.push(99));
    EXPECT_EQ(take(ring), 0U);
    EXPECT_TRUE(ring.push(8));
    EXPECT_FALSE(ring.push(99));
    for (std::uint64_t i = 1; i <= 8; ++i) {
        EXPECT_EQ(take(ring), i);
    }
    EXPECT_EQ(take(ring), std::nullopt);
}

TEST(Ring, OrderIsKeptAcrossTheEdge) {
    Numbers ring;
    std::uint64_t pushed = 0;
    std::uint64_t taken = 0;
    // Three slots a round are enough for 1,000 in 334 rounds, and a ring that is stuck still ends
    for (int round = 0; round < 400; ++round) {
        for (int i = 0; i < 5 && pushed < 1'000; ++i) {
            pushed += ring.push(pushed) ? 1 : 0;
        }
        for (int i = 0; i < 3; ++i) {
            if (const auto got = take(ring)) {
                ASSERT_EQ(*got, taken);
                ++taken;
            }
        }
    }
    EXPECT_EQ(taken, 1'000U);
    EXPECT_EQ(take(ring), std::nullopt);
}

TEST(Ring, AheadSeesWhatHasCome) {
    Numbers ring;
    // Starting at position 6 puts the slots across the ring's edge
    for (std::uint64_t i = 0; i < 6; ++i) {
        ASSERT_TRUE(ring.push(i));
        ASSERT_EQ(take(ring), i);
    }
    for (std::uint64_t i = 0; i < 5; ++i) {
        ASSERT_TRUE(ring.push(10 + i));
    }
    for (std::uint64_t i = 0; i < 5; ++i) {
        EXPECT_EQ(value(ring.ahead(i)), 10 + i);
    }
    EXPECT_EQ(ring.ahead(5), nullptr);
    ASSERT_TRUE(ring.push(15));
    EXPECT_EQ(value(ring.ahead(5)), 15U);
    EXPECT_EQ(take(ring), 10U) << "looking ahead takes nothing";
    EXPECT_EQ(value(ring.ahead(0)), 11U);
    EXPECT_EQ(value(ring.ahead(4)), 15U);
    EXPECT_EQ(ring.ahead(5), nullptr);
}

TEST(Ring, AheadOfAFullRingEndsAtItsLastSlot) {
    Numbers ring;
    for (std::uint64_t i = 0; i < 8; ++i) {
        ASSERT_TRUE(ring.push(i));
    }
    EXPECT_EQ(value(ring.ahead(7)), 7U);
    EXPECT_EQ(ring.ahead(8), nullptr);
    EXPECT_EQ(ring.ahead(1'000'000), nullptr);
}

TEST(Ring, UsesTheSlotsItIsGiven) {
    std::array<std::uint64_t, 4> slots{};
    Ring<std::uint64_t> ring{std::span(slots)};
    EXPECT_TRUE(ring.has_room(4));
    EXPECT_FALSE(ring.has_room(5));
    for (std::uint64_t i = 1; i <= 4; ++i) {
        ASSERT_TRUE(ring.push(i * 11));
    }
    EXPECT_FALSE(ring.push(99));
    EXPECT_EQ(slots, (std::array<std::uint64_t, 4>{11, 22, 33, 44}));
    EXPECT_EQ(ring.front(), slots.data());
    EXPECT_EQ(take(ring), 11U);
    EXPECT_TRUE(ring.push(55));
    EXPECT_EQ(slots.front(), 55U);
}

// Checked in every build, since a wrong count would mix up slots without a word
TEST(RingDeathTest, SlotCountIsAPowerOfTwo) {
    std::array<std::uint64_t, 3> slots{};
    EXPECT_DEATH(Ring<std::uint64_t>{std::span(slots)}, "power of two");
    EXPECT_DEATH(Ring<std::uint64_t>{std::span<std::uint64_t>{}}, "power of two");
}

#ifdef DARKSTAR_ASSERTIONS
TEST(RingDeathTest, PopWithoutAFrontIsABug) {
    Numbers ring;
    EXPECT_DEATH(ring.pop(), "assertion failed");
}
#endif

// Each number is one call: 0 to 3 push, 4 to 6 take, 7 to 17 look that many less 7 ahead
bool agrees_with_deque(const std::vector<std::int64_t>& calls) {
    Numbers ring;
    std::deque<std::uint64_t> model;
    std::uint64_t next = 0;
    for (const std::int64_t call : calls) {
        if (call <= 3) {
            const bool fits = model.size() < 8;
            if (ring.push(next) != fits) {
                return false;
            }
            if (fits) {
                model.push_back(next);
            }
            ++next;
        } else if (call <= 6) {
            const auto expected = model.empty() ? std::nullopt : std::optional(model.front());
            if (take(ring) != expected) {
                return false;
            }
            if (expected) {
                model.pop_front();
            }
        } else {
            const auto count = static_cast<std::size_t>(call - 7);
            const auto expected = count < model.size() ? std::optional(model[count]) : std::nullopt;
            if (value(ring.ahead(count)) != expected) {
                return false;
            }
        }
        // Asked only now and then, since has_room can bring the writer's copy up to date
        const std::size_t free = 8 - model.size();
        if (call == 3 && (!ring.has_room(free) || ring.has_room(free + 1))) {
            return false;
        }
    }
    return true;
}

DARKSTAR_PROPERTY(RingProperty, AgreesWithDeque, testkit::vectors(testkit::integers(0, 17), 200),
                  agrees_with_deque)

}  // namespace
}  // namespace darkstar::core
