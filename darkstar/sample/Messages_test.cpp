#include "darkstar/sample/Messages.h"

#include <gtest/gtest.h>

#include <limits>

namespace darkstar::sample {
namespace {

// Bytes below 0x80 and at or above it: a lost or sign extended top bit changes the result.
constexpr std::uint64_t low = 0x0102030405060708;
constexpr std::uint64_t high = 0xF1F2F3F4F5F6F7F8;
constexpr std::uint64_t other_high = 0x8182838485868788;
constexpr std::uint64_t max = std::numeric_limits<std::uint64_t>::max();

TEST(Messages, PingIsLittleEndian) {
    const auto bytes = encode_ping(PingMessage{.sequence = low, .sent = high});
    const std::array<std::byte, ping_bytes> expected{
        std::byte{0x08}, std::byte{0x07}, std::byte{0x06}, std::byte{0x05},
        std::byte{0x04}, std::byte{0x03}, std::byte{0x02}, std::byte{0x01},
        std::byte{0xF8}, std::byte{0xF7}, std::byte{0xF6}, std::byte{0xF5},
        std::byte{0xF4}, std::byte{0xF3}, std::byte{0xF2}, std::byte{0xF1}};
    EXPECT_EQ(bytes, expected);
}

TEST(Messages, PingRoundTrips) {
    for (const PingMessage original : {PingMessage{.sequence = low, .sent = high},
                                       PingMessage{.sequence = 0, .sent = max},
                                       PingMessage{.sequence = max, .sent = 0}}) {
        EXPECT_EQ(decode_ping(encode_ping(original)), original);
    }
}

TEST(Messages, WrongSizeIsNotAPing) {
    const std::array<std::byte, ping_bytes - 1> too_short{};
    const std::array<std::byte, ping_bytes + 1> too_long{};
    EXPECT_EQ(decode_ping(too_short), std::nullopt);
    EXPECT_EQ(decode_ping(too_long), std::nullopt);
    EXPECT_EQ(decode_ping({}), std::nullopt);
}

TEST(Messages, RecordIsLittleEndian) {
    const auto bytes = encode_record(Record{.sequence = low, .sent = high, .arrived = other_high});
    const std::array<std::byte, record_bytes> expected{
        std::byte{0x08}, std::byte{0x07}, std::byte{0x06}, std::byte{0x05},
        std::byte{0x04}, std::byte{0x03}, std::byte{0x02}, std::byte{0x01},
        std::byte{0xF8}, std::byte{0xF7}, std::byte{0xF6}, std::byte{0xF5},
        std::byte{0xF4}, std::byte{0xF3}, std::byte{0xF2}, std::byte{0xF1},
        std::byte{0x88}, std::byte{0x87}, std::byte{0x86}, std::byte{0x85},
        std::byte{0x84}, std::byte{0x83}, std::byte{0x82}, std::byte{0x81}};
    EXPECT_EQ(bytes, expected);
}

TEST(Messages, RecordRoundTrips) {
    for (const Record original : {Record{.sequence = low, .sent = high, .arrived = other_high},
                                  Record{.sequence = 0, .sent = max, .arrived = 0},
                                  Record{.sequence = max, .sent = 0, .arrived = max}}) {
        EXPECT_EQ(decode_record(encode_record(original)), original);
    }
}

TEST(Messages, WrongSizeIsNotARecord) {
    const std::array<std::byte, record_bytes - 1> too_short{};
    const std::array<std::byte, record_bytes + 1> too_long{};
    EXPECT_EQ(decode_record(too_short), std::nullopt);
    EXPECT_EQ(decode_record(too_long), std::nullopt);
    EXPECT_EQ(decode_record({}), std::nullopt);
}

} // namespace
} // namespace darkstar::sample
