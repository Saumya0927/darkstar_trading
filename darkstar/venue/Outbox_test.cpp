#include "darkstar/venue/Outbox.h"

#include "darkstar/venue/ReplayRig_test.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace darkstar::venue {
namespace {

itch::OrderDelete numbered(std::uint64_t ref, std::uint16_t stock = 1) {
    return {.time = {5}, .ref = ref, .locate = stock, .tracking = 0};
}

struct Taken {
    std::string text;
    unsigned channel;
    platform::Ticks made;
    bool operator==(const Taken&) const = default;
};

// Two publishers with two channels each, and stocks 1 to 4 on channels 0 to 3
struct TwoPublishers {
    std::array<PublishedSlot, 4> first_slots{};
    std::array<PublishedSlot, 4> second_slots{};
    PublishedRing first{first_slots};
    PublishedRing second{second_slots};
    std::array<PublishedRing*, 2> rings{&first, &second};
    Outbox outbox{routes(), rings};

    static Routes routes() {
        Routes routes;
        for (std::uint8_t stock = 1; stock <= 4; ++stock) {
            routes.channel[stock] = static_cast<std::uint8_t>(stock - 1);
        }
        routes.publisher[2] = 1;
        routes.publisher[3] = 1;
        return routes;
    }
    static std::vector<Taken> take(PublishedRing& ring) {
        std::vector<Taken> out;
        while (const PublishedSlot* slot = ring.front()) {
            out.push_back({text_of(slot->bytes()), slot->channel, slot->made});
            ring.pop();
        }
        return out;
    }
    static Taken taken(const auto& message, unsigned channel, platform::Ticks made) {
        return {text_of(bytes_of(message)), channel, made};
    }
};

TEST(Outbox, EachStockGoesToItsChannelsPublisher) {
    TwoPublishers two;
    two.outbox.publish(numbered(10, 2), 100);
    two.outbox.publish(numbered(11, 3), 101);
    two.outbox.publish(day_slot(bytes_of(numbered(12, 4))), 102);
    EXPECT_EQ(two.take(two.first), std::vector{two.taken(numbered(10, 2), 1, 100)});
    EXPECT_EQ(two.take(two.second), (std::vector{two.taken(numbered(11, 3), 2, 101),
                                                 two.taken(numbered(12, 4), 3, 102)}));
    EXPECT_FALSE(two.outbox.waiting());
}

TEST(Outbox, AMessageOfNoStockGoesToEveryPublisher) {
    TwoPublishers two;
    const itch::SystemEvent event{.time = {7}, .locate = 0, .tracking = 0,
                                  .event_code = itch::EventCode::start_of_market_hours};
    two.outbox.publish(event, 9);
    EXPECT_EQ(two.take(two.first), std::vector{two.taken(event, every_channel, 9)});
    EXPECT_EQ(two.take(two.second), std::vector{two.taken(event, every_channel, 9)});
}

TEST(Outbox, WhatAFullRingCannotTakeWaitsInOrder) {
    TwoPublishers two;
    std::vector<Taken> all;
    for (std::uint64_t ref = 0; ref < 11; ++ref) {
        two.outbox.publish(numbered(ref), ref);
        all.push_back(two.taken(numbered(ref), 0, ref));
    }
    EXPECT_TRUE(two.outbox.waiting());
    EXPECT_FALSE(two.outbox.empty_into_rings()) << "the ring is still full";
    std::vector<Taken> got;
    for (int round = 0; round < 3; ++round) {
        // One at a time leaves the ring partly full each round
        ASSERT_NE(two.first.front(), nullptr);
        got.push_back({text_of(two.first.front()->bytes()), 0, two.first.front()->made});
        two.first.pop();
        EXPECT_FALSE(two.outbox.empty_into_rings());
    }
    // A new message must not pass those that wait, even though the ring has room again
    ASSERT_NE(two.first.front(), nullptr);
    got.push_back({text_of(two.first.front()->bytes()), 0, two.first.front()->made});
    two.first.pop();
    two.outbox.publish(numbered(11), 11);
    all.push_back(two.taken(numbered(11), 0, 11));
    bool all_gone = false;
    for (int round = 0; round < 4 && !all_gone; ++round) {
        for (const Taken& message : two.take(two.first)) {
            got.push_back(message);
        }
        all_gone = two.outbox.empty_into_rings();
    }
    EXPECT_TRUE(all_gone);
    EXPECT_FALSE(two.outbox.waiting());
    for (const Taken& message : two.take(two.first)) {
        got.push_back(message);
    }
    EXPECT_EQ(got, all);
}

TEST(Outbox, OneFullPublisherDoesNotHoldBackAnother) {
    TwoPublishers two;
    for (std::uint64_t ref = 0; ref < 5; ++ref) {
        two.outbox.publish(numbered(ref), 0);
    }
    two.outbox.publish(numbered(20, 3), 0);
    EXPECT_EQ(two.take(two.second), std::vector{two.taken(numbered(20, 3), 2, 0)});
    EXPECT_FALSE(two.outbox.empty_into_rings());
    EXPECT_EQ(two.take(two.first).size(), 4U);
    EXPECT_TRUE(two.outbox.empty_into_rings());
    EXPECT_EQ(two.take(two.first), std::vector{two.taken(numbered(4), 0, 0)});
}

TEST(OutboxDeathTest, AChannelWithoutARingEndsTheProgram) {
    GTEST_FLAG_SET(death_test_style, "threadsafe");
    std::array<PublishedSlot, 2> slots{};
    PublishedRing ring(slots);
    const std::array<PublishedRing*, 1> rings{&ring};
    Routes no_publisher;
    no_publisher.channel[7] = 1;
    no_publisher.publisher[1] = 1;
    EXPECT_DEATH(Outbox(no_publisher, rings), "has a publisher with a ring");
    Routes no_channel;
    no_channel.channel[7] = every_channel;
    EXPECT_DEATH(Outbox(no_channel, rings), "has a publisher with a ring");
    EXPECT_DEATH(Outbox(Routes{}, {}), "has a publisher with a ring");
}

TEST(Outbox, IsReusableAfterItHasEmptied) {
    TwoPublishers two;
    for (std::uint64_t round = 0; round < 3; ++round) {
        for (std::uint64_t ref = 0; ref < 6; ++ref) {
            two.outbox.publish(numbered(round * 10 + ref), 0);
        }
        EXPECT_EQ(two.take(two.first).size(), 4U);
        EXPECT_TRUE(two.outbox.empty_into_rings());
        EXPECT_EQ(two.take(two.first),
                  (std::vector{two.taken(numbered(round * 10 + 4), 0, 0),
                               two.taken(numbered(round * 10 + 5), 0, 0)}));
    }
}

}  // namespace
}  // namespace darkstar::venue
