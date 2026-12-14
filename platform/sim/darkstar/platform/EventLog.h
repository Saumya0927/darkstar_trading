#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>

namespace darkstar::platform {

// One event as the log keeps it: 32 bytes when written out (to_bytes), little endian.
struct EventRecord {
    std::int64_t time_ns;
    std::uint64_t payload_hash;  // hash_bytes of the bytes sent, received or appended
    std::uint32_t size;
    std::uint32_t detail;  // a link, socket, file, core or step result
    std::uint16_t machine, program, component, kind;
};

// Time 8, machine 2, program 2, component 2, kind 2, size 4, payload hash 8, detail 4.
std::array<std::byte, 32> to_bytes(const EventRecord& record) noexcept;
EventRecord from_bytes(std::span<const std::byte, 32> bytes) noexcept;
// Eight bytes at a time, the last word zero padded, then the length. Each step is a bijection of
// the running hash, so any one changed word changes the result.
std::uint64_t hash_bytes(std::span<const std::byte> bytes) noexcept;

// Receives the whole log, a batch at a time, when a run keeps all of it.
class EventSink {
public:
    virtual void write(std::span<const EventRecord> records) = 0;

protected:
    ~EventSink() = default;
};

// The most recent part of a run's log, and a running hash of all of it.
class EventLog {
public:
    static constexpr std::uint64_t initial_hash = 0xcbf29ce484222325ULL;
    static constexpr std::size_t sink_batch = 64;  // records handed to a sink at a time
    // One word into the running hash: xor, multiply by an odd constant, fold the high half down.
    static constexpr std::uint64_t mix(std::uint64_t hash, std::uint64_t word) noexcept {
        hash = (hash ^ word) * 0x9E3779B97F4A7C15ULL;
        return hash ^ (hash >> 32);
    }
    static std::uint64_t fold(std::uint64_t hash, const EventRecord& record) noexcept {
        // The words of to_bytes, built in registers.
        const auto w0 = static_cast<std::uint64_t>(record.time_ns);
        const std::uint64_t w1 = std::uint64_t{record.machine} | std::uint64_t{record.program} << 16 |
                                 std::uint64_t{record.component} << 32 | std::uint64_t{record.kind} << 48;
        const std::uint64_t w2 = std::uint64_t{record.size} | record.payload_hash << 32;
        const std::uint64_t w3 = record.payload_hash >> 32 | std::uint64_t{record.detail} << 32;
        return mix(mix(mix(mix(hash, w0), w1), w2), w3);
    }

    std::uint64_t hash() const noexcept { return hash_; }
    std::uint64_t count() const noexcept { return count_; }
    std::span<const EventRecord> recent() const noexcept { return {ring_.get(), filled_}; }

    void configure(std::size_t ring_records, EventSink* sink);
    void append(const EventRecord& record) {
        hash_ = fold(hash_, record);
        ++count_;
        if (filled_ == capacity_) [[unlikely]] {
            make_room();
        }
        ring_[filled_++] = record;
    }
    void finish();  // hands the records not yet written to the sink

private:
    void make_room();
    std::unique_ptr<EventRecord[]> ring_;  // left uninitialised: only filled entries are read
    std::size_t capacity_ = 0;
    std::size_t filled_ = 0;
    EventSink* sink_ = nullptr;
    std::uint64_t hash_ = initial_hash;
    std::uint64_t count_ = 0;
};

}  // namespace darkstar::platform
