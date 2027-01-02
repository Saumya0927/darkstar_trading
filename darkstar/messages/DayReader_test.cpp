#include "darkstar/messages/DayReader.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <span>
#include <type_traits>
#include <vector>

namespace darkstar::messages {
namespace {

static_assert(!std::is_copy_constructible_v<DayReader> && !std::is_copy_assignable_v<DayReader>);

// Each of the 23 ITCH lengths in turn
constexpr std::array<std::size_t, 23> itch_lengths{12, 39, 25, 20, 26, 35, 12, 28, 35, 21, 36, 40,
                                                   31, 36, 23, 19, 35, 44, 40, 19, 50, 20, 48};

void append_message(std::vector<std::byte>& day, std::size_t length, unsigned seed) {
    day.push_back(std::byte{static_cast<unsigned char>(length >> 8)});
    day.push_back(std::byte{static_cast<unsigned char>(length & 0xFF)});
    for (std::size_t i = 0; i < length; ++i) {
        day.push_back(std::byte{static_cast<unsigned char>(std::size_t{seed} * 31 + i * 7)});
    }
}

std::vector<std::byte> built_day() {
    std::vector<std::byte> day;
    for (unsigned m = 0; m < 300; ++m) {
        append_message(day, itch_lengths[m % itch_lengths.size()], m);
    }
    return day;
}

// Checks each delivered message in place against the next one in the day, copying nothing
struct Matches {
    std::span<const std::byte> day;
    std::size_t at = 0;
    std::uint64_t count = 0;
    bool same = true;
    void operator()(std::span<const std::byte> message) {
        const std::size_t end = at + 2 + message.size();
        same = same && end <= day.size() &&
               std::to_integer<std::size_t>(day[at]) == message.size() >> 8 &&
               std::to_integer<std::size_t>(day[at + 1]) == (message.size() & 0xFF) &&
               std::memcmp(day.data() + at + 2, message.data(), message.size()) == 0;
        at = end;
        ++count;
    }
    [[nodiscard]] bool whole_day() const { return same && at == day.size(); }
};

// The reader holds 64 KiB so tests keep it off the stack
std::unique_ptr<DayReader> reader() { return std::make_unique<DayReader>(); }

TEST(DayReader, SplitsAtEveryPosition) {
    const std::vector<std::byte> day = built_day();
    const std::span<const std::byte> whole(day);
    for (std::size_t split = 0; split <= day.size(); ++split) {
        auto r = reader();
        Matches got{.day = whole};
        r->feed(whole.first(split), got);
        r->feed(whole.subspan(split), got);
        ASSERT_TRUE(got.whole_day()) << "split at " << split;
        ASSERT_EQ(got.count, 300U);
        ASSERT_EQ(r->messages(), 300U);
        ASSERT_EQ(r->pending(), 0U);
        ASSERT_FALSE(r->failed());
    }
    for (std::size_t chunk = 1; chunk <= 64; ++chunk) {
        auto r = reader();
        Matches got{.day = whole};
        for (std::size_t at = 0; at < day.size(); at += chunk) {
            r->feed(whole.subspan(at, std::min(chunk, day.size() - at)), got);
        }
        ASSERT_TRUE(got.whole_day()) << "chunks of " << chunk;
        ASSERT_EQ(r->pending(), 0U);
    }
}

// Only a message cut at a chunk's edge is copied. One whole in a chunk arrives where it lies
TEST(DayReader, DeliversWholeMessagesInPlace) {
    const std::vector<std::byte> day = built_day();
    auto r = reader();
    bool in_place = true;
    r->feed(day, [&](std::span<const std::byte> message) {
        const auto* first = message.data();
        in_place = in_place && std::greater_equal<>{}(first, day.data()) &&
                   std::less_equal<>{}(first + message.size(), day.data() + day.size());
    });
    EXPECT_TRUE(in_place);
    EXPECT_EQ(r->messages(), 300U);
}

TEST(DayReader, EmptyChunkAndSplitLength) {
    std::vector<std::byte> day;
    append_message(day, 19, 1);
    const std::span<const std::byte> whole(day);
    auto r = reader();
    Matches got{.day = whole};
    r->feed({}, got);
    EXPECT_EQ(got.count, 0U);
    EXPECT_EQ(r->pending(), 0U);
    r->feed(whole.first(1), got);
    EXPECT_EQ(r->pending(), 1U);
    r->feed({}, got);
    EXPECT_EQ(r->pending(), 1U);
    r->feed(whole.subspan(1), got);
    EXPECT_TRUE(got.whole_day());
    EXPECT_EQ(r->pending(), 0U);
}

TEST(DayReader, ZeroLengthFails) {
    // Splits inside the first message, inside the zero length and right after it
    for (const std::size_t split :
         {std::size_t{0}, std::size_t{10}, std::size_t{22}, std::size_t{23}}) {
        std::vector<std::byte> day;
        append_message(day, 19, 1);
        day.push_back(std::byte{0});
        day.push_back(std::byte{0});
        append_message(day, 19, 2);
        const std::span<const std::byte> whole(day);
        auto r = reader();
        Matches got{.day = whole};
        r->feed(whole.first(split), got);
        r->feed(whole.subspan(split), got);
        EXPECT_TRUE(r->failed()) << split;
        EXPECT_EQ(got.count, 1U) << split;
        EXPECT_EQ(r->messages(), 1U) << split;
        EXPECT_EQ(r->pending(), 0U) << split;
        r->feed(whole, got);
        EXPECT_EQ(got.count, 1U) << "nothing more after failing, split at " << split;
    }
}

TEST(DayReader, TruncatedEndLeavesPending) {
    std::vector<std::byte> day;
    append_message(day, 36, 1);
    append_message(day, 36, 2);
    auto r = reader();
    Matches got{.day = day};
    r->feed(std::span<const std::byte>(day).first(day.size() - 1), got);
    EXPECT_EQ(got.count, 1U);
    EXPECT_EQ(r->pending(), 2U + 36U - 1U);
    EXPECT_FALSE(r->failed());
}

// Whole, then split inside the length, at the very start of the message, in its middle and just
// past it
TEST(DayReader, LongestMessage) {
    std::vector<std::byte> day;
    append_message(day, 65'535, 9);
    append_message(day, 19, 3);
    const std::span<const std::byte> whole(day);
    for (const std::size_t split : {std::size_t{0}, std::size_t{1}, std::size_t{2},
                                    std::size_t{32'768}, day.size() - 21, day.size()}) {
        auto r = reader();
        Matches got{.day = whole};
        r->feed(whole.first(split), got);
        r->feed(whole.subspan(split), got);
        EXPECT_TRUE(got.whole_day()) << split;
        EXPECT_EQ(got.count, 2U) << split;
    }
}

// Asks for every message of the chunk
void take_all(DayReader& reader, std::span<const std::byte> chunk, Matches& got) {
    reader.give(chunk);
    while (const auto message = reader.next()) {
        got(*message);
    }
}

TEST(DayReader, GiveThenNextEqualsFeed) {
    const std::vector<std::byte> day = built_day();
    const std::span<const std::byte> whole(day);
    for (std::size_t split = 0; split <= day.size(); ++split) {
        auto r = reader();
        Matches got{.day = whole};
        take_all(*r, whole.first(split), got);
        take_all(*r, whole.subspan(split), got);
        ASSERT_TRUE(got.whole_day()) << "split at " << split;
        ASSERT_EQ(r->messages(), 300U);
        ASSERT_EQ(r->pending(), 0U);
        ASSERT_FALSE(r->next().has_value());
    }
    for (std::size_t chunk = 1; chunk <= 64; ++chunk) {
        auto r = reader();
        Matches got{.day = whole};
        for (std::size_t at = 0; at < day.size(); at += chunk) {
            take_all(*r, whole.subspan(at, std::min(chunk, day.size() - at)), got);
        }
        ASSERT_TRUE(got.whole_day()) << "chunks of " << chunk;
    }
}

TEST(DayReader, NextKeepsWhatIsLeftForTheNextChunk) {
    std::vector<std::byte> day;
    append_message(day, 19, 1);
    append_message(day, 36, 2);
    append_message(day, 12, 3);
    const std::span<const std::byte> whole(day);
    auto r = reader();
    Matches got{.day = whole};
    take_all(*r, whole.first(30), got);
    EXPECT_EQ(got.count, 1U);
    EXPECT_EQ(r->pending(), 30U - 21U);
    EXPECT_FALSE(r->next().has_value());
    EXPECT_EQ(r->pending(), 30U - 21U) << "asking again loses nothing";

    // The message cut in two stays whole while the caller holds it, and so does the place after it
    r->give(whole.subspan(30));
    const auto cut = r->next();
    ASSERT_TRUE(cut.has_value());
    EXPECT_EQ(r->messages(), 2U);
    got(cut.value_or(std::span<const std::byte>{}));
    while (const auto message = r->next()) {
        got(*message);
    }
    EXPECT_TRUE(got.whole_day());
}

TEST(DayReader, NothingAfterAZeroLength) {
    for (const std::size_t split : {std::size_t{0}, std::size_t{10}, std::size_t{22}, std::size_t{23}}) {
        std::vector<std::byte> day;
        append_message(day, 19, 1);
        day.resize(day.size() + 2);
        append_message(day, 19, 2);
        const std::span<const std::byte> whole(day);
        auto r = reader();
        Matches got{.day = whole};
        take_all(*r, whole.first(split), got);
        take_all(*r, whole.subspan(split), got);
        take_all(*r, whole, got);
        EXPECT_TRUE(r->failed()) << split;
        EXPECT_EQ(got.count, 1U) << split;
        EXPECT_EQ(r->messages(), 1U) << split;
        EXPECT_EQ(r->pending(), 0U) << split;
    }
}

}  // namespace
}  // namespace darkstar::messages
