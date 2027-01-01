#include "darkstar/messages/Reassembler.h"
#include "darkstar/messages/Codec_test.h"

#include "darkstar/testkit/Generators.h"
#include "darkstar/testkit/Property.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <span>
#include <tuple>
#include <vector>

namespace darkstar::messages::soup {
namespace {

using namespace codec_test;

using Bytes = std::vector<std::byte>;

// A packet with its own bytes, which outlive the reassembler's buffer
struct Packet {
    SoupType type{};
    Bytes payload;
    bool operator==(const Packet&) const = default;
};

Packet copy_of(const SoupPacket& packet) {
    return {.type = packet.type, .payload = Bytes(packet.payload.begin(), packet.payload.end())};
}

Bytes stream_of(const std::vector<Packet>& packets) {
    Bytes stream;
    for (const Packet& packet : packets) {
        Bytes bytes(header_bytes + packet.payload.size());
        static_cast<void>(encode(SoupPacket{.type = packet.type, .payload = packet.payload},
                                 bytes));
        stream.insert(stream.end(), bytes.begin(), bytes.end());
    }
    return stream;
}

// Plays TCP: the bytes arrive in reads of at most read_size, each followed by every whole packet
std::vector<Packet> feed(Reassembler& reassembler, std::span<const std::byte> bytes,
                         std::size_t read_size) {
    std::vector<Packet> packets;
    while (!bytes.empty()) {
        const std::span<std::byte> space = reassembler.space();
        const std::size_t size = std::min({read_size, bytes.size(), space.size()});
        if (size == 0) {
            ADD_FAILURE() << "no space for the next read";
            return packets;
        }
        std::ranges::copy(bytes.first(size), space.begin());
        reassembler.received(size);
        bytes = bytes.subspan(size);
        while (const auto packet = reassembler.next()) {
            packets.push_back(copy_of(*packet));
        }
    }
    return packets;
}

Packet data(std::size_t payload, unsigned char fill) {
    return {.type = SoupType::sequenced, .payload = Bytes(payload, std::byte{fill})};
}

// The sizes of an Order Accepted and an Order Executed
const std::vector<Packet> accepted_then_executed{data(64, 0xAA), data(36, 0xEE)};

TEST(Reassembler, HoldsTheStartOfAPacketForTheNextRead) {
    const Bytes stream = stream_of(accepted_then_executed);
    ASSERT_EQ(stream.size(), 106U);
    Reassembler reassembler;
    EXPECT_EQ(feed(reassembler, std::span(stream).first(80), 80),
              std::vector{accepted_then_executed[0]});
    EXPECT_EQ(feed(reassembler, std::span(stream).subspan(80), 80),
              std::vector{accepted_then_executed[1]});
    EXPECT_FALSE(reassembler.failed());
}

TEST(Reassembler, AnySplitGivesTheSamePackets) {
    std::vector<Packet> packets = accepted_then_executed;
    packets.insert(packets.begin() + 1, {.type = SoupType::server_heartbeat, .payload = {}});
    const Bytes stream = stream_of(packets);
    for (std::size_t cut = 0; cut <= stream.size(); ++cut) {
        Reassembler reassembler;
        std::vector<Packet> got = feed(reassembler, std::span(stream).first(cut), stream.size());
        std::ranges::copy(feed(reassembler, std::span(stream).subspan(cut), stream.size()),
                          std::back_inserter(got));
        EXPECT_EQ(got, packets) << "cut at " << cut;
    }
    for (std::size_t read_size = 1; read_size <= 80; ++read_size) {
        Reassembler reassembler;
        EXPECT_EQ(feed(reassembler, stream, read_size), packets) << "reads of " << read_size;
    }
}

TEST(Reassembler, PacketsFromOneReadStayValidTogether) {
    const Bytes stream = stream_of(accepted_then_executed);
    Reassembler reassembler;
    std::ranges::copy(stream, reassembler.space().begin());
    reassembler.received(stream.size());
    const SoupPacket first = reassembler.next().value_or(SoupPacket{});
    const SoupPacket second = reassembler.next().value_or(SoupPacket{});
    EXPECT_FALSE(reassembler.next().has_value());
    EXPECT_EQ(copy_of(first), accepted_then_executed[0]);
    EXPECT_EQ(copy_of(second), accepted_then_executed[1]);
}

TEST(Reassembler, LengthLimits) {
    const std::vector<Packet> shortest{{.type = SoupType::client_heartbeat, .payload = {}}};
    const std::vector<Packet> longest{data(max_payload, 7)};
    for (const auto& allowed : {shortest, longest}) {
        Reassembler reassembler;
        EXPECT_EQ(feed(reassembler, stream_of(allowed), reassembler_bytes), allowed);
        EXPECT_FALSE(reassembler.failed());
    }
    for (const auto& length :
         {from<2>({0x00, 0x00}), from<2>({0x04, 0x01}), from<2>({0xFF, 0xFF})}) {
        // A good packet, the bad length, then a good packet that must never come out
        Bytes stream = stream_of({data(5, 1)});
        stream.insert(stream.end(), length.begin(), length.end());
        Reassembler reassembler;
        EXPECT_EQ(feed(reassembler, stream, reassembler_bytes), std::vector{data(5, 1)});
        EXPECT_TRUE(reassembler.failed());
        EXPECT_TRUE(feed(reassembler, stream_of({data(5, 2)}), reassembler_bytes).empty());
        EXPECT_TRUE(reassembler.failed());
    }
}

// Fifty times the buffer's size in packets up to the longest, whatever the reads are
TEST(Reassembler, LongStreamsReuseTheBuffer) {
    std::vector<Packet> packets;
    packets.reserve(200);
    for (std::size_t i = 0; i < 200; ++i) {
        packets.push_back(data(i * 37 % (max_payload + 1), static_cast<unsigned char>(i)));
    }
    const Bytes stream = stream_of(packets);
    for (const std::size_t read_size : {1U, 7U, 100U, 1'000U, 1'026U, 2'048U}) {
        Reassembler reassembler;
        EXPECT_EQ(feed(reassembler, stream, read_size), packets) << "reads of " << read_size;
    }
}

TEST(Reassembler, SpaceHoldsTheRestOfAnyPacket) {
    const Bytes stream = stream_of({data(10, 1), data(max_payload, 2)});
    Reassembler reassembler;
    // All but the last byte of the longest packet is held
    EXPECT_EQ(feed(reassembler, std::span(stream).first(stream.size() - 1), 500).size(), 1U);
    EXPECT_EQ(reassembler.space().size(), reassembler_bytes - (header_bytes + max_payload - 1));
}

// The start of an answer cut off by a lost connection must not join the next connection's bytes
TEST(Reassembler, ResetForgetsTheLastConnection) {
    const Bytes stream = stream_of(accepted_then_executed);
    Reassembler reassembler;
    EXPECT_TRUE(feed(reassembler, std::span(stream).first(13), 80).empty());
    reassembler.reset();
    EXPECT_EQ(feed(reassembler, stream, 80), accepted_then_executed);
    EXPECT_TRUE(feed(reassembler, from<2>({0x00, 0x00}), 80).empty());
    EXPECT_TRUE(reassembler.failed());
    reassembler.reset();
    EXPECT_FALSE(reassembler.failed());
    EXPECT_EQ(feed(reassembler, stream, 80), accepted_then_executed);
}

#ifdef DARKSTAR_ASSERTIONS
TEST(Reassembler, MisuseAsserts) {
    Reassembler reassembler;
    EXPECT_DEATH(reassembler.received(reassembler.space().size() + 1),
                 "assertion failed: bytes <= buffer_");
    // A full buffer that next was never called on leaves no space
    reassembler.received(reassembler.space().size());
    EXPECT_DEATH(static_cast<void>(reassembler.space()), "assertion failed: last_ < buffer_");
}
#endif

DARKSTAR_PROPERTY(Reassembler, AnyPacketsInAnyReads,
                  testkit::tuples(testkit::vectors(testkit::bytes(300), 20),
                                  testkit::integers(1, reassembler_bytes)),
                  [](const std::tuple<std::vector<Bytes>, std::int64_t>& drawn) {
    const auto& [payloads, read_size] = drawn;
    std::vector<Packet> packets;
    packets.reserve(payloads.size());
    for (const Bytes& payload : payloads) {
        packets.push_back({.type = SoupType::unsequenced, .payload = payload});
    }
    Reassembler reassembler;
    return feed(reassembler, stream_of(packets), static_cast<std::size_t>(read_size)) == packets &&
           !reassembler.failed();
});

}  // namespace
}  // namespace darkstar::messages::soup
