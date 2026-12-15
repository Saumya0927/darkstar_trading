#include "darkstar/sample/Messages.h"

#include <gtest/gtest.h>

namespace darkstar::sample {
namespace {

TEST(Messages, PingIsLittleEndian) {
    const auto bytes = encode_ping(Ping{0x0102030405060708, 0x1112131415161718});
    const std::array<std::byte, 16> expected{
        std::byte{0x08}, std::byte{0x07}, std::byte{0x06}, std::byte{0x05},
        std::byte{0x04}, std::byte{0x03}, std::byte{0x02}, std::byte{0x01},
        std::byte{0x18}, std::byte{0x17}, std::byte{0x16}, std::byte{0x15},
        std::byte{0x14}, std::byte{0x13}, std::byte{0x12}, std::byte{0x11}};
    EXPECT_EQ(bytes, expected);
}

TEST(Messages, PingRoundTrips) {
    const Ping original{0x0102030405060708, 0x1112131415161718};
    const auto bytes = encode_ping(original);
    EXPECT_EQ(decode_ping(bytes), original);
}

TEST(Messages, WrongSizeIsNotAPing) {
    const std::array<std::byte, 5> too_short{ };
    const std::array<std::byte, 17> too_long{ };
    EXPECT_EQ(decode_ping(too_short), std::nullopt);
    EXPECT_EQ(decode_ping(too_long), std::nullopt);
}

TEST(Messages, RecordIsLittleEndian) {
    const auto bytes = encode_record(Record{0x0102030405060708, 0x1112131415161718, 0x2122232425262728});
    const std::array<std::byte, 24> expected{
        std::byte{0x08}, std::byte{0x07}, std::byte{0x06}, std::byte{0x05},
        std::byte{0x04}, std::byte{0x03}, std::byte{0x02}, std::byte{0x01},
        std::byte{0x18}, std::byte{0x17}, std::byte{0x16}, std::byte{0x15},
        std::byte{0x14}, std::byte{0x13}, std::byte{0x12}, std::byte{0x11},
        std::byte{0x28}, std::byte{0x27}, std::byte{0x26}, std::byte{0x25},
        std::byte{0x24}, std::byte{0x23}, std::byte{0x22}, std::byte{0x21}};
    EXPECT_EQ(bytes, expected);
}

TEST(Messages, RecordRoundTrips) {
    const Record original{0x0102030405060708, 0x1112131415161718, 0x2122232425262728};
    const auto bytes = encode_record(original);
    EXPECT_EQ(decode_record(bytes), original);
}

TEST(Messages, WrongSizeIsNotARecord) {
    const std::array<std::byte, 23> too_short{};
    const std::array<std::byte, 25> too_long{};
    EXPECT_EQ(decode_record(too_short), std::nullopt);
    EXPECT_EQ(decode_record(too_long), std::nullopt);
}

} // namespace
} // namespace darkstar::sample
