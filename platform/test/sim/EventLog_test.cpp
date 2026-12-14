#include "darkstar/platform/EventLog.h"

#include <gtest/gtest.h>

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <set>
#include <vector>

namespace darkstar::platform {
namespace {

std::vector<std::byte> payload(std::size_t n) {
    std::vector<std::byte> out(n);
    for (std::size_t i = 0; i < n; ++i) {
        out[i] = static_cast<std::byte>(i * 37 + 11);
    }
    return out;
}

// Every single changed bit, anywhere in the payload, changes the hash.
TEST(EventLog, EveryBitOfThePayloadCounts) {
    for (const std::size_t n : {1U, 7U, 8U, 9U, 37U, 64U}) {
        const auto base = payload(n);
        const std::uint64_t h = hash_bytes(base);
        for (std::size_t bit = 0; bit < 8 * n; ++bit) {
            auto changed = base;
            changed[bit / 8] ^= static_cast<std::byte>(1U << (bit % 8));
            EXPECT_NE(hash_bytes(changed), h) << "length " << n << " bit " << bit;
        }
    }
}

// A trailing zero byte is not the same payload.
TEST(EventLog, LengthCounts) {
    std::set<std::uint64_t> seen;
    std::vector<std::byte> bytes;
    for (int n = 0; n <= 24; ++n) {
        EXPECT_TRUE(seen.insert(hash_bytes(bytes)).second) << "length " << n;
        bytes.push_back(std::byte{0});
    }
}

// A change high in a word still reaches the low half of the hash, so later words cannot cancel it
// by carries alone: the weakness of a plain multiply per word.
TEST(EventLog, HighBitsSpreadDownward) {
    auto base = payload(16);
    const std::uint64_t h = hash_bytes(base);
    for (std::size_t bit = 56; bit < 64; ++bit) {
        auto changed = base;
        changed[bit / 8] ^= static_cast<std::byte>(1U << (bit % 8));
        EXPECT_NE(static_cast<std::uint32_t>(hash_bytes(changed)), static_cast<std::uint32_t>(h))
            << "bit " << bit;
    }
    EventRecord r{};
    r.time_ns = 1'000;
    EventRecord top = r;
    top.time_ns ^= std::int64_t{1} << 62;
    EXPECT_NE(static_cast<std::uint32_t>(EventLog::fold(EventLog::initial_hash, r)),
              static_cast<std::uint32_t>(EventLog::fold(EventLog::initial_hash, top)));
}

// Every field of a record counts.
TEST(EventLog, EveryRecordFieldCounts) {
    const EventRecord base{5, 6, 7, 8, 1, 2, 3, 4};
    const std::uint64_t h = EventLog::fold(EventLog::initial_hash, base);
    for (std::size_t bit = 0; bit < std::size_t{8} * 32; ++bit) {
        auto bytes = to_bytes(base);
        bytes[bit / 8] ^= static_cast<std::byte>(1U << (bit % 8));
        EventRecord changed = base;
        changed.time_ns = std::bit_cast<std::int64_t>(std::array{bytes[0], bytes[1], bytes[2], bytes[3],
                                                                 bytes[4], bytes[5], bytes[6], bytes[7]});
        changed.machine = std::bit_cast<std::uint16_t>(std::array{bytes[8], bytes[9]});
        changed.program = std::bit_cast<std::uint16_t>(std::array{bytes[10], bytes[11]});
        changed.component = std::bit_cast<std::uint16_t>(std::array{bytes[12], bytes[13]});
        changed.kind = std::bit_cast<std::uint16_t>(std::array{bytes[14], bytes[15]});
        changed.size = std::bit_cast<std::uint32_t>(std::array{bytes[16], bytes[17], bytes[18], bytes[19]});
        changed.payload_hash = std::bit_cast<std::uint64_t>(std::array{
            bytes[20], bytes[21], bytes[22], bytes[23], bytes[24], bytes[25], bytes[26], bytes[27]});
        changed.detail = std::bit_cast<std::uint32_t>(std::array{bytes[28], bytes[29], bytes[30], bytes[31]});
        EXPECT_NE(EventLog::fold(EventLog::initial_hash, changed), h) << "bit " << bit;
    }
}

EventRecord numbered(std::int64_t n) {
    EventRecord r{};
    r.time_ns = n;
    r.detail = static_cast<std::uint32_t>(n * 7);
    return r;
}

// Without a sink the log keeps the most recent records, oldest first, and hashes all of them.
TEST(EventLog, RingKeepsTheMostRecentInOrder) {
    EventLog log;
    log.configure(8, nullptr);
    std::uint64_t hash = EventLog::initial_hash;
    for (std::int64_t n = 0; n < 21; ++n) {
        log.append(numbered(n));
        hash = EventLog::fold(hash, numbered(n));
    }
    const auto recent = log.recent();
    ASSERT_GE(recent.size(), 4U);
    for (std::size_t i = 0; i < recent.size(); ++i) {
        EXPECT_EQ(recent[i].time_ns, 21 - static_cast<std::int64_t>(recent.size()) + static_cast<std::int64_t>(i));
    }
    EXPECT_EQ(log.count(), 21U);
    EXPECT_EQ(log.hash(), hash);
}

// Reading a record back from its 32 bytes gives every field as it was.
TEST(EventLog, FromBytesUndoesToBytes) {
    const EventRecord r{-0x0102030405060708LL, 0x6162636465666768ULL, 0x51525354U, 0x71727374U,
                        0x1112, 0x2122, 0x3132, 0x4142};
    const EventRecord back = from_bytes(to_bytes(r));
    EXPECT_EQ(back.time_ns, r.time_ns);
    EXPECT_EQ(back.payload_hash, r.payload_hash);
    EXPECT_EQ(back.size, r.size);
    EXPECT_EQ(back.detail, r.detail);
    EXPECT_EQ(back.machine, r.machine);
    EXPECT_EQ(back.program, r.program);
    EXPECT_EQ(back.component, r.component);
    EXPECT_EQ(back.kind, r.kind);
}

// With a sink, records reach it in small batches whatever ring size was asked for, so a run that
// dies loses only the few the sink has not yet been handed.
TEST(EventLog, SinkIsHandedRecordsSoon) {
    struct Counting final : EventSink {
        std::size_t seen = 0;
        void write(std::span<const EventRecord> records) override { seen += records.size(); }
    } sink;
    EventLog log;
    log.configure(65'536, &sink);
    for (std::int64_t n = 0; n < 200; ++n) {
        log.append(numbered(n));
    }
    EXPECT_GE(sink.seen, 200 - EventLog::sink_batch);
    log.finish();
    EXPECT_EQ(sink.seen, 200U);
}

}  // namespace
}  // namespace darkstar::platform
