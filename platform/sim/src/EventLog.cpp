#include "darkstar/platform/EventLog.h"

#include <cstring>

namespace darkstar::platform {

namespace {

template <class T>
std::size_t put(std::array<std::byte, 32>& out, std::size_t at, T value) noexcept {
    std::memcpy(out.data() + at, &value, sizeof value);  // little endian on x86-64
    return at + sizeof value;
}

}  // namespace

std::array<std::byte, 32> to_bytes(const EventRecord& r) noexcept {
    std::array<std::byte, 32> out{};
    std::size_t at = put(out, 0, r.time_ns);
    at = put(out, at, r.machine);
    at = put(out, at, r.program);
    at = put(out, at, r.component);
    at = put(out, at, r.kind);
    at = put(out, at, r.size);
    at = put(out, at, r.payload_hash);
    put(out, at, r.detail);
    return out;
}

EventRecord from_bytes(std::span<const std::byte, 32> bytes) noexcept {
    EventRecord r{};
    const auto get = [&](std::size_t at, auto& field) { std::memcpy(&field, bytes.data() + at, sizeof field); };
    get(0, r.time_ns);
    get(8, r.machine);
    get(10, r.program);
    get(12, r.component);
    get(14, r.kind);
    get(16, r.size);
    get(20, r.payload_hash);
    get(28, r.detail);
    return r;
}

std::uint64_t hash_bytes(std::span<const std::byte> bytes) noexcept {
    std::uint64_t hash = EventLog::initial_hash;
    std::size_t at = 0;
    for (; at + 8 <= bytes.size(); at += 8) {
        std::uint64_t word = 0;
        std::memcpy(&word, bytes.data() + at, 8);
        hash = EventLog::mix(hash, word);
    }
    if (at < bytes.size()) {
        std::uint64_t word = 0;
        std::memcpy(&word, bytes.data() + at, bytes.size() - at);
        hash = EventLog::mix(hash, word);
    }
    return EventLog::mix(hash, bytes.size());
}

void EventLog::configure(std::size_t ring_records, EventSink* sink) {
    // With a sink the ring is only a batch, kept small so a run that dies loses few records.
    capacity_ = sink != nullptr ? sink_batch : ring_records < 2 ? 2 : ring_records;
    ring_ = std::make_unique_for_overwrite<EventRecord[]>(capacity_);
    filled_ = 0;
    sink_ = sink;
}

void EventLog::make_room() {
    if (sink_ != nullptr) {
        sink_->write(std::span<const EventRecord>(ring_.get(), filled_));
        filled_ = 0;
    } else {
        // Keep the newer half so the ring always holds the most recent records in order
        const std::size_t half = capacity_ / 2;
        std::memmove(ring_.get(), ring_.get() + half, (capacity_ - half) * sizeof(EventRecord));
        filled_ = capacity_ - half;
    }
}

void EventLog::finish() {
    if (sink_ != nullptr && filled_ > 0) {
        sink_->write(std::span<const EventRecord>(ring_.get(), filled_));
        filled_ = 0;
    }
}

}  // namespace darkstar::platform
