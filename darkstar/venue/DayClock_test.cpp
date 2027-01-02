#include "darkstar/venue/DayClock.h"

#include "darkstar/testkit/Generators.h"
#include "darkstar/testkit/Property.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <tuple>

namespace darkstar::venue {
namespace {

using messages::DayNanos;

constexpr std::uint64_t second = 1'000'000'000;
constexpr DayNanos open{34'200 * second};  // 09:30
constexpr std::uint64_t ghz_2_4 = 2'400'000'000;
// Not 0, so a clock that forgot to take the start away would show
constexpr platform::Ticks began = 7'000'000'000'000;

constexpr DayNanos after_open(std::uint64_t nanos) { return DayNanos{open.value + nanos}; }

DayClock running(Pace pace, std::uint64_t ticks_per_second = ghz_2_4) {
    DayClock clock(pace, open, ticks_per_second);
    clock.begin_window(began);
    return clock;
}

TEST(DayClock, DueToTheTick) {
    const DayClock clock = running(Pace::real);
    EXPECT_TRUE(clock.due(after_open(0), began));
    EXPECT_FALSE(clock.due(after_open(1'000), began + 2'399));
    EXPECT_TRUE(clock.due(after_open(1'000), began + 2'400));
    // One nanosecond is 2.4 ticks, so the third tick is the first at which it has passed
    EXPECT_FALSE(clock.due(after_open(1), began + 2));
    EXPECT_TRUE(clock.due(after_open(1), began + 3));
}

TEST(DayClock, StillExactAtTheEndOfTheDay) {
    const DayClock clock = running(Pace::real);
    constexpr std::uint64_t close = 23'400 * second;
    constexpr platform::Ticks at_close = began + 23'400 * ghz_2_4;
    EXPECT_FALSE(clock.due(after_open(close), at_close - 1));
    EXPECT_TRUE(clock.due(after_open(close), at_close));
    EXPECT_FALSE(clock.due(after_open(close + 1), at_close + 2));
    EXPECT_TRUE(clock.due(after_open(close + 1), at_close + 3));
    EXPECT_EQ(clock.now(at_close), after_open(close));
}

// A step may have read the clock just before the window began
TEST(DayClock, AReadingFromBeforeTheWindowCountsAsItsStart) {
    const DayClock clock = running(Pace::real);
    EXPECT_EQ(clock.now(began - 1), open);
    EXPECT_TRUE(clock.due(open, began - 1));
    EXPECT_FALSE(clock.due(after_open(1), began - 1));
}

TEST(DayClock, TheWindowWaitsUntilItBegins) {
    for (const Pace pace : {Pace::real, Pace::full}) {
        DayClock clock(pace, open, ghz_2_4);
        EXPECT_TRUE(clock.due(DayNanos{open.value - 1}, 0));
        EXPECT_FALSE(clock.due(open, began)) << "nobody has begun the window";
        clock.begin_window(began);
        EXPECT_TRUE(clock.due(DayNanos{open.value - 1}, began));
        EXPECT_TRUE(clock.due(open, began));
    }
}

TEST(DayClock, AtFullPaceEverythingIsDueAndTheLastMessageIsTheTime) {
    DayClock clock = running(Pace::full);
    EXPECT_TRUE(clock.due(after_open(23'400 * second), began));
    clock.played(after_open(5));
    EXPECT_EQ(clock.now(began), after_open(5));
    EXPECT_EQ(clock.now(began + ghz_2_4), after_open(5));
}

TEST(DayClock, BeforeTheWindowTheLastMessageIsTheTime) {
    DayClock clock(Pace::real, open, ghz_2_4);
    EXPECT_EQ(clock.now(began), DayNanos{});
    constexpr DayNanos four_in_the_morning{14'400 * second};
    clock.played(four_in_the_morning);
    EXPECT_EQ(clock.now(began), four_in_the_morning);
    clock.begin_window(began);
    EXPECT_EQ(clock.now(began), open);
}

TEST(DayClock, NowNeverGoesBack) {
    DayClock full = running(Pace::full);
    full.played(after_open(10));
    full.played(after_open(5));
    EXPECT_EQ(full.now(began), after_open(10));
    DayClock real = running(Pace::real);
    real.played(after_open(10));
    EXPECT_EQ(real.now(began), after_open(10));
    EXPECT_EQ(real.now(began + 240), after_open(100));
}

// A message may only be played when the time the venue would put on an order of ours has reached it
DARKSTAR_PROPERTY(DayClock, DueExactlyWhenNowHasReachedIt,
                  testkit::tuples(testkit::integers(900'000'000, 5'000'000'000),
                                  testkit::integers(0, 200'000'000'000'000),
                                  testkit::integers(-3, 3)),
                  [](const std::tuple<std::int64_t, std::int64_t, std::int64_t>& value) {
                      const auto [rate, elapsed, offset] = value;
                      const DayClock clock = running(Pace::real, static_cast<std::uint64_t>(rate));
                      const platform::Ticks at = began + static_cast<std::uint64_t>(elapsed);
                      const DayNanos now = clock.now(at);
                      const DayNanos message{now.value + static_cast<std::uint64_t>(offset)};
                      return now >= open &&
                             (message < open || clock.due(message, at) == (message <= now));
                  })

}  // namespace
}  // namespace darkstar::venue
