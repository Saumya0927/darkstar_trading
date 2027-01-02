// The real day through the venue's own books, with no orders of ours. Every message must come back
// as Nasdaq sent it
#include "darkstar/platform/Machine.h"
#include "darkstar/venue/DayClock.h"
#include "darkstar/venue/DayFile_test.h"
#include "darkstar/venue/Outbox.h"
#include "darkstar/venue/Replayer.h"
#include "darkstar/venue/Slots.h"

#include <dhft/Market.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace darkstar::venue {
namespace {

TEST(VenueDay, EveryMessageComesBack) {
    constexpr std::size_t slots = std::size_t{1} << 14;
    constexpr dhft::MarketLimits limits{.orders = std::size_t{1} << 21,
                                        .levels = std::size_t{1} << 20};
    const platform::Machine machine{platform::CorePlan{}};
    auto file = machine.open_input(DayFile::path());
    if (!file && file.error().kind == platform::Error::Kind::not_found) {
        GTEST_SKIP() << "no day file at " << DayFile::path();
    }
    ASSERT_TRUE(file.has_value()) << DayFile::path();
    DayFile day_file(std::move(*file));

    const platform::Memory books = machine.memory(dhft::Market::bytes_needed(limits));
    dhft::Market market(limits, books.bytes());
    std::vector<DaySlot> day_slots(slots);
    std::vector<PublishedSlot> published_slots(slots);
    DayRing day(day_slots);
    PublishedRing published(published_slots);
    const std::array<PublishedRing*, 1> rings{&published};
    Outbox outbox(Routes{}, rings);
    DayClock clock(Pace::full, {}, 1'000'000'000);
    clock.begin_window(0);
    Replayer replayer(market, clock, outbox);

    // What was given, by message number. No more than a ring of them are ever on their way
    std::vector<DaySlot> given(slots);
    std::uint64_t count = 0;
    std::uint64_t equal = 0;
    std::uint64_t different = 0;
    bool ended = false;
    std::size_t played = 1;
    while (played != 0) {
        while (!ended && day.has_room(1)) {
            const auto message = day_file.next();
            ended = !message;
            if (message) {
                given[count++ % slots] = *message;
            }
            ASSERT_TRUE(day.push(message.value_or(DaySlot{})));
        }
        played = replayer.play(day, 0, slots);
        while (const PublishedSlot* slot = published.front()) {
            const DaySlot& expected = given[(equal + different) % slots];
            (std::ranges::equal(slot->bytes(), expected.bytes()) ? equal : different) += 1;
            published.pop();
        }
        // One message too many or too few would make every later one differ
        ASSERT_EQ(different, 0U) << "message " << equal << " came back different";
    }
    EXPECT_TRUE(day_file.whole());
    EXPECT_FALSE(outbox.waiting());
    EXPECT_EQ(count, 423'285'709U);
    EXPECT_EQ(equal, 423'285'709U);
}

}  // namespace
}  // namespace darkstar::venue
