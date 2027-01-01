#include "darkstar/messages/MoldUdp64.h"
#include "darkstar/messages/Codec_test.h"
#include "darkstar/messages/Text.h"

#include "darkstar/testkit/Generators.h"
#include "darkstar/testkit/Property.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <span>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

namespace darkstar::messages::mold {
namespace {

using namespace codec_test;

constexpr SessionName darkstar01{'D', 'A', 'R', 'K', 'S', 'T', 'A', 'R', '0', '1'};

// Session DARKSTAR01, sequence 1, count 2, then the day's first System Event and Stock Directory
const auto two = from<75>({
    0x44, 0x41, 0x52, 0x4B, 0x53, 0x54, 0x41, 0x52, 0x30, 0x31,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01,
    0x00, 0x02,
    0x00, 0x0C,
    0x53, 0x00, 0x00, 0x00, 0x00, 0x09, 0xF6, 0x49, 0xC8, 0x0C, 0xD3, 0x4F,
    0x00, 0x27,
    0x52, 0x00, 0x01, 0x00, 0x00, 0x0A, 0x37, 0xD4, 0xC8, 0x05, 0x0B, 0x41, 0x20, 0x20, 0x20,
    0x20, 0x20, 0x20, 0x20, 0x4E, 0x20, 0x00, 0x00, 0x00, 0x64, 0x4E, 0x43, 0x5A, 0x20, 0x50,
    0x4E, 0x20, 0x31, 0x4E, 0x00, 0x00, 0x00, 0x00, 0x4E,
});

using Numbered = std::vector<std::pair<std::uint64_t, std::vector<std::byte>>>;

// A packet's header, every message it yields and where the walk stopped, or nothing if refused
struct Read {
    DownstreamHeader header;
    Numbered messages;
    Walk walk;
    bool operator==(const Read&) const = default;
};

std::optional<Read> read_all(std::span<const std::byte> bytes) {
    const auto packet = DownstreamPacket::read(bytes);
    if (!packet) {
        return std::nullopt;
    }
    Read out{.header = packet->header(), .messages = {}, .walk = {}};
    out.walk = packet->for_each_message([&](std::uint64_t sequence,
                                            std::span<const std::byte> message) {
        out.messages.emplace_back(sequence, std::vector<std::byte>(message.begin(), message.end()));
    });
    return out;
}

// Stands in for a packet read refused. Its walk is not whole so a test expecting one fails
const Read not_read{.header = {}, .messages = {}, .walk = {}};

std::optional<std::uint16_t> count_of(std::span<const std::byte> bytes) {
    return DownstreamPacket::read(bytes).transform(
        [](const DownstreamPacket& packet) { return packet.message_count(); });
}

std::vector<std::byte> bytes_of(std::span<const std::byte> s) { return {s.begin(), s.end()}; }

// A 20 byte packet with sequence 7 and the given count
std::array<std::byte, header_bytes> header_only(std::uint16_t count) {
    std::array<std::byte, header_bytes> out{};
    encode(DownstreamHeader{.sequence = 7, .count = count, .session = darkstar01}, out);
    return out;
}

TEST(MoldUdp64, ReadsPacketOfTwo) {
    const Read expected{
        .header = {.sequence = 1, .count = 2, .session = darkstar01},
        .messages = {{1, bytes_of(std::span(two).subspan(22, 12))},
                     {2, bytes_of(std::span(two).subspan(36, 39))}},
        .walk = {.next_sequence = 3, .whole = true},
    };
    EXPECT_EQ(read_all(two), expected);
    EXPECT_EQ(count_of(two), std::optional<std::uint16_t>{2});
}

TEST(MoldUdp64, HeaderEncodesExactly) {
    std::array<std::byte, header_bytes> out{};
    encode(DownstreamHeader{.sequence = 1, .count = 2, .session = darkstar01}, out);
    EXPECT_TRUE(std::ranges::equal(out, std::span(two).first(header_bytes)));
}

TEST(MoldUdp64, HeartbeatAndEndOfSession) {
    for (const std::uint16_t count : {heartbeat, end_of_session}) {
        const Read expected{.header = {.sequence = 7, .count = count, .session = darkstar01},
                            .messages = {},
                            .walk = {.next_sequence = 7, .whole = true}};
        EXPECT_EQ(read_all(header_only(count)), expected);
        EXPECT_EQ(count_of(header_only(count)), std::optional<std::uint16_t>{0}) << count;
        std::array<std::byte, header_bytes + 1> longer{};
        std::ranges::copy(header_only(count), longer.begin());
        EXPECT_FALSE(read_all(longer).has_value()) << count;
    }
}

TEST(MoldUdp64, ShortHeaderRejected) {
    EXPECT_FALSE(read_all(std::span(two).first(header_bytes - 1)).has_value());
    EXPECT_FALSE(read_all({}).has_value());
}

TEST(MoldUdp64, MalformedStopsAtFirstBadBlock) {
    const DownstreamHeader header{.sequence = 1, .count = 2, .session = darkstar01};
    const Numbered first_only{{1, bytes_of(std::span(two).subspan(22, 12))}};
    const Numbered both{{1, bytes_of(std::span(two).subspan(22, 12))},
                        {2, bytes_of(std::span(two).subspan(36, 39))}};
    const auto expect = [](std::span<const std::byte> bytes, const DownstreamHeader& h,
                           const Numbered& delivered) {
        const Walk stopped{.next_sequence = 1 + delivered.size(), .whole = false};
        EXPECT_EQ(read_all(bytes), (Read{.header = h, .messages = delivered, .walk = stopped}));
    };
    // The second block runs one byte past the end
    expect(std::span(two).first(74), header, first_only);
    // A byte after the last block
    std::array<std::byte, 76> extra{};
    std::ranges::copy(two, extra.begin());
    expect(extra, header, both);
    // A count of three over two blocks
    auto three = two;
    three[19] = std::byte{3};
    expect(three, {.sequence = 1, .count = 3, .session = darkstar01}, both);
    // The second block's length one more than its bytes
    auto long_block = two;
    long_block[35] = std::byte{0x28};
    expect(long_block, header, first_only);
    // Only half of a length left, for the second block and for the first
    expect(std::span(two).first(35), header, first_only);
    expect(std::span(two).first(21), header, {});
    // The first block claims every byte a length can
    auto huge = two;
    huge[20] = std::byte{0xFF};
    huge[21] = std::byte{0xFF};
    expect(huge, header, {});
}

TEST(MoldUdp64, ZeroLengthBlockIsDelivered) {
    std::array<std::byte, header_bytes + 2> packet{};
    std::ranges::copy(header_only(1), packet.begin());
    const Read expected{.header = {.sequence = 7, .count = 1, .session = darkstar01},
                        .messages = {{7, {}}},
                        .walk = {.next_sequence = 8, .whole = true}};
    EXPECT_EQ(read_all(packet), expected);
}

TEST(MoldUdp64, PackerExactFit) {
    std::array<std::byte, 40> buffer{};
    Packer packer(buffer, darkstar01, 5);
    const std::array<std::byte, 8> message{std::byte{1}, std::byte{2}, std::byte{3}, std::byte{4},
                                           std::byte{5}, std::byte{6}, std::byte{7}, std::byte{8}};
    EXPECT_TRUE(packer.add(message));
    EXPECT_TRUE(packer.add(message));
    const auto before = buffer;
    EXPECT_FALSE(packer.add({}));
    EXPECT_EQ(buffer, before);
    EXPECT_EQ(packer.next_sequence(), 7U);
    const auto sent = packer.finish();
    EXPECT_EQ(sent.size(), buffer.size());
    const std::vector<std::byte> eight = bytes_of(message);
    const Read expected{.header = {.sequence = 5, .count = 2, .session = darkstar01},
                        .messages = {{5, eight}, {6, eight}},
                        .walk = {.next_sequence = 7, .whole = true}};
    EXPECT_EQ(read_all(sent), expected);
}

TEST(MoldUdp64, PackerRefusalWritesNothing) {
    std::array<std::byte, 45> buffer{};
    Packer packer(buffer, darkstar01, 5);
    const std::array<std::byte, 8> eight{};
    EXPECT_TRUE(packer.add(eight));
    EXPECT_TRUE(packer.add(eight));
    // Five bytes are left, one short of a four byte message's block
    const auto before = buffer;
    EXPECT_FALSE(packer.add(std::array<std::byte, 4>{}));
    EXPECT_EQ(buffer, before);
    EXPECT_TRUE(packer.add(std::array<std::byte, 3>{std::byte{9}, std::byte{9}, std::byte{9}}));
    EXPECT_EQ(packer.finish().size(), buffer.size());
    EXPECT_EQ(packer.next_sequence(), 8U);
}

// Every byte of the sequence number differs and the length needs both of its bytes
TEST(MoldUdp64, WideNumbersSurvive) {
    constexpr std::uint64_t wide = 0x0102'0304'0506'0708;
    std::array<std::byte, 1'400> buffer{};
    Packer packer(buffer, darkstar01, wide);
    const std::vector<std::byte> message(300, std::byte{9});
    EXPECT_TRUE(packer.add(message));
    EXPECT_EQ(packer.next_sequence(), wide + 1);
    const Read expected{.header = {.sequence = wide, .count = 1, .session = darkstar01},
                        .messages = {{wide, message}},
                        .walk = {.next_sequence = wide + 1, .whole = true}};
    EXPECT_EQ(read_all(packer.finish()), expected);
}

// A receiver compares the end with what it expects next to drop a packet it already has
TEST(MoldUdp64, EndSequenceIsOnePastTheLastMessage) {
    const auto end_of = [](std::span<const std::byte> bytes) {
        return DownstreamPacket::read(bytes).transform(
            [](const DownstreamPacket& packet) { return packet.end_sequence(); });
    };
    EXPECT_EQ(end_of(two), std::optional<std::uint64_t>{3});
    EXPECT_EQ(end_of(header_only(heartbeat)), std::optional<std::uint64_t>{7});
    EXPECT_EQ(end_of(header_only(end_of_session)), std::optional<std::uint64_t>{7});
}

TEST(MoldUdp64, PackerRestartsInTheSameBuffer) {
    std::array<std::byte, 64> buffer{};
    Packer packer(buffer, darkstar01, 5);
    const std::vector<std::byte> first(30, std::byte{1});
    const std::vector<std::byte> second(3, std::byte{2});
    EXPECT_TRUE(packer.add(first));
    EXPECT_FALSE(packer.add(first));
    EXPECT_EQ(packer.finish().size(), 52U);
    packer.restart();
    EXPECT_EQ(packer.next_sequence(), 6U);
    EXPECT_TRUE(packer.add(second));
    const Read expected{.header = {.sequence = 6, .count = 1, .session = darkstar01},
                        .messages = {{6, second}},
                        .walk = {.next_sequence = 7, .whole = true}};
    EXPECT_EQ(read_all(packer.finish()), expected);
}

TEST(MoldUdp64, PackerWithNoMessagesMakesAHeartbeat) {
    std::array<std::byte, 64> buffer{};
    buffer.fill(std::byte{0xFF});
    Packer packer(buffer, darkstar01, 7);
    EXPECT_TRUE(std::ranges::equal(packer.finish(), header_only(heartbeat)));
}

#ifdef DARKSTAR_ASSERTIONS
TEST(MoldUdp64, PackerMisuseAsserts) {
    std::vector<std::byte> buffer(100'000);
    EXPECT_DEATH(Packer(std::span(buffer).first(21), darkstar01, 1),
                 "assertion failed: buffer\\.size\\(\\) >= ");
    Packer small(std::span(buffer).first(40), darkstar01, 1);
    EXPECT_DEATH(static_cast<void>(small.add(std::span(buffer).first(19))),
                 "assertion failed: message\\.size\\(\\) <= buffer_");
    // It fits the buffer but not its own 2 byte length
    Packer large(buffer, darkstar01, 1);
    EXPECT_DEATH(static_cast<void>(large.add(std::span(buffer).first(65'536))),
                 "assertion failed: message\\.size\\(\\) <= longest_message");
}
#endif

// A walk may not throw when its callback cannot, and takes only callbacks it can call
template <class F>
concept Walkable = requires(const DownstreamPacket& packet, F f) { packet.for_each_message(f); };
using Callback = void (*)(std::uint64_t, std::span<const std::byte>);
using QuietCallback = void (*)(std::uint64_t, std::span<const std::byte>) noexcept;
static_assert(noexcept(std::declval<const DownstreamPacket&>().for_each_message(
    std::declval<QuietCallback&>())));
static_assert(!noexcept(std::declval<const DownstreamPacket&>().for_each_message(
    std::declval<Callback&>())));
static_assert(Walkable<Callback> && !Walkable<void (*)(std::span<const std::byte>)>);
static_assert(!std::is_copy_constructible_v<Packer> && !std::is_copy_assignable_v<Packer>);
static_assert(plain<DownstreamHeader, RequestPacket>);

TEST(MoldUdp64, PackerNeverWritesEndOfSessionCount) {
    std::vector<std::byte> buffer(header_bytes + 2 * std::size_t{end_of_session});
    Packer packer(buffer, darkstar01, 1);
    for (std::uint16_t i = 0; i + 1 < end_of_session; ++i) {
        ASSERT_TRUE(packer.add({}));
    }
    EXPECT_FALSE(packer.add({}));
    const auto got = read_all(packer.finish()).value_or(not_read);
    EXPECT_EQ(got.header.count, end_of_session - 1);
    EXPECT_EQ(got.messages.size(), std::size_t{end_of_session} - 1);
    EXPECT_TRUE(got.walk.whole);
}

TEST(MoldUdp64, PackerRoundTrip) {
    std::vector<std::vector<std::byte>> sent;
    sent.reserve(2'000);
    for (std::size_t i = 0; i < 2'000; ++i) {
        sent.emplace_back(i % 51, std::byte{static_cast<unsigned char>(i)});
    }
    Numbered got;
    std::array<std::byte, 1'400> buffer{};
    std::uint64_t next = 1;
    std::size_t i = 0;
    while (i < sent.size()) {
        Packer packer(buffer, darkstar01, next);
        while (i < sent.size() && packer.add(sent[i])) {
            ++i;
        }
        next = packer.next_sequence();
        const Read packet = read_all(packer.finish()).value_or(not_read);
        ASSERT_TRUE(packet.walk.whole);
        ASSERT_EQ(packet.walk.next_sequence, next);
        std::ranges::copy(packet.messages, std::back_inserter(got));
    }
    ASSERT_EQ(got.size(), sent.size());
    for (std::size_t k = 0; k < got.size(); ++k) {
        EXPECT_EQ(got[k].first, k + 1);
        EXPECT_EQ(got[k].second, sent[k]);
    }
}

// Packets of any size from the smallest that holds a 64 byte message up to 1,400 bytes
constexpr std::int64_t smallest_buffer = header_bytes + block_length.size + 64;

// Every message comes back in order and numbered, and a packet is closed only when the next
// message really did not fit
DARKSTAR_PROPERTY(MoldUdp64, PackedMessagesReadBack,
                  testkit::tuples(testkit::integers(smallest_buffer, 1'400),
                                  testkit::vectors(testkit::bytes(64), 200)),
                  [](const std::tuple<std::int64_t, std::vector<std::vector<std::byte>>>& drawn) {
    const auto& [size, sent] = drawn;
    std::vector<std::byte> buffer(static_cast<std::size_t>(size));
    Numbered got;
    std::uint64_t next = 1;
    std::size_t i = 0;
    while (i < sent.size()) {
        Packer packer(buffer, darkstar01, next);
        while (i < sent.size() && packer.add(sent[i])) {
            ++i;
        }
        next = packer.next_sequence();
        const auto packet = packer.finish();
        const bool closed_early =
            i < sent.size() && packet.size() + block_length.size + sent[i].size() <= buffer.size();
        const Read read = read_all(packet).value_or(not_read);
        if (closed_early || !read.walk.whole) {
            return false;
        }
        std::ranges::copy(read.messages, std::back_inserter(got));
    }
    if (got.size() != sent.size()) {
        return false;
    }
    for (std::size_t k = 0; k < got.size(); ++k) {
        if (got[k].first != k + 1 || got[k].second != sent[k]) {
            return false;
        }
    }
    return true;
});

TEST(MoldUdp64, RequestRoundTrips) {
    const RequestPacket request{.sequence = 0x0102030405060708, .count = 0x090A,
                                .session = darkstar01};
    std::array<std::byte, header_bytes> bytes{};
    encode(request, bytes);
    EXPECT_EQ(bytes, from<20>({0x44, 0x41, 0x52, 0x4B, 0x53, 0x54, 0x41, 0x52, 0x30, 0x31, 0x01,
                               0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A}));
    EXPECT_EQ(decode_request(bytes), request);
    EXPECT_FALSE(decode_request(std::span(bytes).first(header_bytes - 1)).has_value());
    std::array<std::byte, header_bytes + 1> longer{};
    EXPECT_FALSE(decode_request(longer).has_value());
}

TEST(MoldUdp64, Renders) {
    EXPECT_EQ(rendered(DownstreamHeader{.sequence = 1, .count = 2, .session = darkstar01}),
              "DownstreamHeader session=\"DARKSTAR01\" sequence=1 count=2");
    EXPECT_EQ(rendered(RequestPacket{.sequence = 3, .count = 4, .session = darkstar01}),
              "RequestPacket session=\"DARKSTAR01\" sequence=3 count=4");
}

}  // namespace
}  // namespace darkstar::messages::mold
