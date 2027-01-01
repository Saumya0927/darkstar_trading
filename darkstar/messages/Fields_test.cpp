#include "darkstar/messages/Fields.h"
#include "darkstar/messages/Types.h"

#include "darkstar/testkit/Property.h"

#include <gtest/gtest.h>

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace darkstar::messages {
namespace {

enum class Letter : char { a = 'A', b = 'B' };
enum class Code16 : std::uint16_t {};
enum class Flag : bool {};

static_assert(WireInteger<std::uint8_t> && WireInteger<std::uint64_t>);
static_assert(!WireInteger<char> && !WireInteger<std::int32_t> && !WireInteger<bool>);
static_assert(WireCode<Letter> && WireCode<Code16> && !WireCode<Flag>);

constexpr std::int64_t lowest = std::numeric_limits<std::int64_t>::min();
constexpr std::int64_t highest = std::numeric_limits<std::int64_t>::max();
constexpr std::byte marker{0xA5};
constexpr Symbol vod{'V', 'O', 'D', ' ', ' ', ' ', ' ', ' '};

namespace layout::order_delete {
inline constexpr Code<Letter, 0> type;
inline constexpr BigEndian<std::uint16_t, 1> locate;
inline constexpr BigEndian<std::uint16_t, 3> tracking;
inline constexpr TimeField<6, 5> time;
inline constexpr BigEndian<std::uint64_t, 11> ref;
inline constexpr std::size_t bytes = 19;
static_assert(tiling_error(bytes, type, locate, tracking, time, ref) == 0);
}  // namespace layout::order_delete

// The result names the first field out of place, for a failing assert to say which one
using Two = BigEndian<std::uint16_t, 0>;
static_assert(tiling_error(4, Two{}, BigEndian<std::uint16_t, 2>{}) == 0);
static_assert(tiling_error(4, BigEndian<std::uint16_t, 1>{}, BigEndian<std::uint16_t, 3>{}) == 1);
static_assert(tiling_error(5, Two{}, BigEndian<std::uint16_t, 3>{}) == 2);
static_assert(tiling_error(4, BigEndian<std::uint32_t, 0>{}, BigEndian<std::uint16_t, 2>{}) == 2);
static_assert(tiling_error(5, Two{}, BigEndian<std::uint16_t, 2>{}) == 3);

template <std::size_t N>
std::array<std::byte, N> from(const std::array<unsigned char, N>& raw) {
    std::array<std::byte, N> out{};
    for (std::size_t i = 0; i < N; ++i) {
        out[i] = std::byte{raw[i]};
    }
    return out;
}

// VOD and its five spaces at offset 3 with marker bytes on both sides
std::array<std::byte, 13> vod_at_3() {
    return from<13>({0xA5, 0xA5, 0xA5, 'V', 'O', 'D', ' ', ' ', ' ', ' ', ' ', 0xA5, 0xA5});
}

TEST(Fields, BigEndianReadsMostSignificantFirst) {
    std::array<std::byte, 36> m{};
    m[22] = std::byte{0x05};
    m[23] = std::byte{0xDC};
    EXPECT_EQ(read(m, BigEndian<std::uint32_t, 20>{}), 1'500U);
}

TEST(Fields, BigEndian48) {
    const auto first_add_order_time = from<6>({0x0D, 0x18, 0xC2, 0xEE, 0x38, 0xB2});
    EXPECT_EQ(read(first_add_order_time, BigEndian48<0>{}), 14'400'000'768'178U);
    const auto largest = from<6>({0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF});
    EXPECT_EQ(read(largest, BigEndian48<0>{}), 281'474'976'710'655U);
}

// The marker bytes around each field catch a write that spills over
DARKSTAR_PROPERTY(Fields, WriteThenRead, testkit::integers(lowest, highest),
                  [](std::int64_t drawn) {
    const auto v = std::bit_cast<std::uint64_t>(drawn);
    const std::uint64_t v48 = v & 0xFFFF'FFFF'FFFF;
    std::array<std::byte, 24> m{};
    m.fill(marker);
    write(m, BigEndian<std::uint8_t, 1>{}, static_cast<std::uint8_t>(v));
    write(m, BigEndian<std::uint16_t, 3>{}, static_cast<std::uint16_t>(v));
    write(m, BigEndian<std::uint32_t, 6>{}, static_cast<std::uint32_t>(v));
    write(m, BigEndian48<11>{}, v48);
    const bool values = read(m, BigEndian<std::uint8_t, 1>{}) == static_cast<std::uint8_t>(v) &&
                        read(m, BigEndian<std::uint16_t, 3>{}) == static_cast<std::uint16_t>(v) &&
                        read(m, BigEndian<std::uint32_t, 6>{}) == static_cast<std::uint32_t>(v) &&
                        read(m, BigEndian48<11>{}) == v48;
    const bool markers = m[0] == marker && m[2] == marker && m[5] == marker && m[10] == marker &&
                         m[17] == marker;
    std::array<std::byte, 10> wide{};
    wide.fill(marker);
    write(wide, BigEndian<std::uint64_t, 1>{}, v);
    return values && markers && read(wide, BigEndian<std::uint64_t, 1>{}) == v &&
           wide[0] == marker && wide[9] == marker;
})

TEST(Fields, WriteTakesAnyValueThatFits) {
    std::array<std::byte, 6> m{};
    write(m, BigEndian<std::uint16_t, 0>{}, 7);
    write(m, BigEndian<std::uint32_t, 2>{}, std::uint8_t{200});
    EXPECT_EQ(read(m, BigEndian<std::uint16_t, 0>{}), 7U);
    EXPECT_EQ(read(m, BigEndian<std::uint32_t, 2>{}), 200U);
}

TEST(Fields, AlphaKeepsPadding) {
    EXPECT_EQ(read(vod_at_3(), Alpha<8, 3>{}), vod);
}

TEST(Fields, AlphaWritesInPlace) {
    std::array<std::byte, 13> m{};
    m.fill(marker);
    write(m, Alpha<8, 3>{}, vod);
    EXPECT_EQ(m, vod_at_3());
}

// Undefined values come from bytes because the lint rejects casting a constant to one
TEST(Fields, CodeHoldsAnyByte) {
    std::array<std::byte, 20> m{};
    m[19] = std::byte{'Z'};
    const Letter z = read(m, Code<Letter, 19>{});
    EXPECT_NE(z, Letter::a);
    EXPECT_NE(z, Letter::b);
    EXPECT_EQ(static_cast<char>(z), 'Z');

    m[19] = std::byte{200};
    std::array<std::byte, 20> copy{};
    write(copy, Code<Letter, 19>{}, read(m, Code<Letter, 19>{}));
    EXPECT_EQ(copy[19], std::byte{200});
}

TEST(Fields, TwoByteCodeIsBigEndian) {
    const auto m = from<2>({0x01, 0x02});
    const Code16 code = read(m, Code<Code16, 0>{});
    EXPECT_EQ(static_cast<std::uint16_t>(code), 258);
    std::array<std::byte, 2> copy{};
    write(copy, Code<Code16, 0>{}, code);
    EXPECT_EQ(copy, m);
}

// The day's first Add Order prices VOD at $19.84
TEST(Fields, FourBytePriceWidens) {
    const auto m = from<4>({0x00, 0x03, 0x07, 0x00});
    EXPECT_EQ(read(m, PriceField<4, 0>{}), Price{198'400});
    std::array<std::byte, 4> copy{};
    write(copy, PriceField<4, 0>{}, Price{198'400});
    EXPECT_EQ(copy, m);
    const auto largest = from<4>({0xFF, 0xFF, 0xFF, 0xFF});
    EXPECT_EQ(read(largest, PriceField<4, 0>{}), Price{4'294'967'295});
}

// A wire price above the largest int64 reads as negative and still writes back unchanged
TEST(Fields, EightBytePricesAreBitForBit) {
    const auto m = from<8>({0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01});
    EXPECT_EQ(read(m, PriceField<8, 0>{}), Price{lowest + 1});
    EXPECT_EQ(read(m, Price8Field<0>{}), Price8{lowest + 1});
    std::array<std::byte, 8> copy{};
    write(copy, PriceField<8, 0>{}, Price{lowest + 1});
    EXPECT_EQ(copy, m);
    copy.fill(std::byte{0});
    write(copy, Price8Field<0>{}, Price8{lowest + 1});
    EXPECT_EQ(copy, m);
}

TEST(Fields, TimesReadAsDayNanos) {
    const auto six = from<6>({0x0D, 0x18, 0xC2, 0xEE, 0x38, 0xB2});
    const auto eight = from<8>({0x00, 0x00, 0x0D, 0x18, 0xC2, 0xEE, 0x38, 0xB2});
    const DayNanos first_add_order{14'400'000'768'178};
    EXPECT_EQ(read(six, TimeField<6, 0>{}), first_add_order);
    EXPECT_EQ(read(eight, TimeField<8, 0>{}), first_add_order);
    std::array<std::byte, 6> six_copy{};
    std::array<std::byte, 8> eight_copy{};
    write(six_copy, TimeField<6, 0>{}, first_add_order);
    write(eight_copy, TimeField<8, 0>{}, first_add_order);
    EXPECT_EQ(six_copy, six);
    EXPECT_EQ(eight_copy, eight);
}

DARKSTAR_PROPERTY(Fields, TypedFieldsRoundTrip, testkit::integers(lowest, highest),
                  [](std::int64_t drawn) {
    const auto v = std::bit_cast<std::uint64_t>(drawn);
    const Price four{static_cast<std::int64_t>(v & 0xFFFF'FFFF)};
    const DayNanos six{v & 0xFFFF'FFFF'FFFF};
    std::array<std::byte, 34> m{};
    write(m, PriceField<4, 0>{}, four);
    write(m, PriceField<8, 4>{}, Price{drawn});
    write(m, Price8Field<12>{}, Price8{drawn});
    write(m, TimeField<6, 20>{}, six);
    write(m, TimeField<8, 26>{}, DayNanos{v});
    return read(m, PriceField<4, 0>{}) == four && read(m, PriceField<8, 4>{}) == Price{drawn} &&
           read(m, Price8Field<12>{}) == Price8{drawn} && read(m, TimeField<6, 20>{}) == six &&
           read(m, TimeField<8, 26>{}) == DayNanos{v};
})

// The day's first Order Delete
TEST(Fields, SampleLayoutReadsOrderDelete) {
    const auto m = from<19>({0x44, 0x1D, 0x21, 0x00, 0x00, 0x0D, 0x18, 0xC4, 0x68, 0x88,
                             0x95, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05, 0xF4});
    namespace d = layout::order_delete;
    EXPECT_EQ(static_cast<char>(read(m, d::type)), 'D');
    EXPECT_EQ(read(m, d::locate), 7'457U);
    EXPECT_EQ(read(m, d::tracking), 0U);
    EXPECT_EQ(read(m, d::time), DayNanos{14'400'025'561'237});
    EXPECT_EQ(read(m, d::ref), 1'524U);
}

#ifdef DARKSTAR_ASSERTIONS
constexpr const char* past_the_end =
    "Fields\\.h:[0-9]+: assertion failed: field\\.end\\(\\) <= message\\.size\\(\\)";
#endif

TEST(Fields, ReadPastTheEndAsserts) {
#ifdef DARKSTAR_ASSERTIONS
    const std::array<std::byte, 4> m{};
    EXPECT_DEATH(static_cast<void>(read(m, BigEndian<std::uint32_t, 2>{})), past_the_end);
    EXPECT_DEATH(static_cast<void>(read(m, Alpha<4, 1>{})), past_the_end);
#else
    GTEST_SKIP() << "assertions are off in this build";
#endif
}

TEST(Fields, WritePastTheEndAsserts) {
#ifdef DARKSTAR_ASSERTIONS
    std::array<std::byte, 4> m{};
    EXPECT_DEATH(write(m, BigEndian<std::uint32_t, 2>{}, 0), past_the_end);
    EXPECT_DEATH(write(m, Alpha<4, 1>{}, std::array<char, 4>{}), past_the_end);
#else
    GTEST_SKIP() << "assertions are off in this build";
#endif
}

TEST(Fields, Write48RejectsValuesThatDoNotFit) {
#ifdef DARKSTAR_ASSERTIONS
    std::array<std::byte, 6> m{};
    EXPECT_DEATH(write(m, BigEndian48<0>{}, std::uint64_t{1} << 48),
                 "Fields\\.h:[0-9]+: assertion failed: value >> 48 == 0");
    EXPECT_DEATH(write(m, TimeField<6, 0>{}, DayNanos{std::uint64_t{1} << 48}),
                 "Fields\\.h:[0-9]+: assertion failed: value >> 48 == 0");
#else
    GTEST_SKIP() << "assertions are off in this build";
#endif
}

TEST(Fields, FourBytePriceRejectsPricesThatDoNotFit) {
#ifdef DARKSTAR_ASSERTIONS
    std::array<std::byte, 4> m{};
    constexpr const char* does_not_fit = "Fields\\.h:[0-9]+: assertion failed: 0 <= price\\.value";
    EXPECT_DEATH(write(m, PriceField<4, 0>{}, Price{-1}), does_not_fit);
    EXPECT_DEATH(write(m, PriceField<4, 0>{}, Price{4'294'967'296}), does_not_fit);
#else
    GTEST_SKIP() << "assertions are off in this build";
#endif
}

}  // namespace
}  // namespace darkstar::messages
