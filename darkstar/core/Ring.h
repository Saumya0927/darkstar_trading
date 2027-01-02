#pragma once

#include "darkstar/platform/Assert.h"
#include "darkstar/platform/CacheLine.h"

#include <array>
#include <atomic>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <type_traits>

namespace darkstar::core {

// Hands slots from one thread to one other thread, in order and without locks. Ring<Slot, 8> holds
// its 8 slots itself, and Ring<Slot> uses slots it is given, such as on huge pages
template <class Slot, std::size_t Count = std::dynamic_extent>
class Ring {
    static constexpr bool given = Count == std::dynamic_extent;
    static_assert(std::is_trivially_copyable_v<Slot>);
    static_assert(given || std::has_single_bit(Count), "the slot count must be a power of two");

public:
    Ring() requires(!given) = default;
    explicit Ring(std::span<Slot> slots) noexcept requires(given) : slots_(slots) {
        // Checked in release too, where a wrong count would hand out the wrong slots
        if (!std::has_single_bit(slots.size())) {
            platform::assertion_failed("the slot count must be a power of two", __FILE__, __LINE__);
        }
    }
    Ring(const Ring&) = delete;
    Ring& operator=(const Ring&) = delete;

    [[nodiscard]] std::size_t capacity() const noexcept { return slots_.size(); }

    // For the writing thread. False when the ring is full
    [[nodiscard]] bool push(const Slot& slot) noexcept;
    // For the writing thread. Whether the next count pushes will all succeed
    [[nodiscard]] bool has_room(std::size_t count) noexcept;

    // For the reading thread. The oldest slot, which stays valid until pop. Null when empty
    [[nodiscard]] const Slot* front() noexcept;
    // For the reading thread. Frees the slot front gave
    void pop() noexcept;
    // For the reading thread. The slot count places behind the front, or null before it has come
    [[nodiscard]] const Slot* ahead(std::size_t count) noexcept;

private:
    // Positions only grow and a slot's place is its position's low bits
    [[nodiscard]] Slot& slot_at(std::uint64_t position) noexcept {
        return slots_[static_cast<std::size_t>(position) & (slots_.size() - 1)];
    }

    using Slots = std::conditional_t<given, std::span<Slot>, std::array<Slot, given ? 1 : Count>>;

    // Each side changes only its own line. It keeps the last count it read of the other side's,
    // since reading a line the other core is changing is the slow part
    struct alignas(platform::no_false_sharing) Writer {
        std::atomic<std::uint64_t> written{0};
        std::uint64_t freed_seen = 0;
    };
    struct alignas(platform::no_false_sharing) Reader {
        std::atomic<std::uint64_t> freed{0};
        std::uint64_t written_seen = 0;
    };

    Writer writer_;
    Reader reader_;
    alignas(platform::no_false_sharing) Slots slots_{};
};

template <class Slot, std::size_t Count>
bool Ring<Slot, Count>::push(const Slot& slot) noexcept {
    if (!has_room(1)) {
        return false;
    }
    const std::uint64_t position = writer_.written.load(std::memory_order_relaxed);
    slot_at(position) = slot;
    writer_.written.store(position + 1, std::memory_order_release);
    return true;
}

template <class Slot, std::size_t Count>
bool Ring<Slot, Count>::has_room(std::size_t count) noexcept {
    const std::uint64_t position = writer_.written.load(std::memory_order_relaxed);
    if (slots_.size() - (position - writer_.freed_seen) < count) {
        writer_.freed_seen = reader_.freed.load(std::memory_order_acquire);
        return slots_.size() - (position - writer_.freed_seen) >= count;
    }
    return true;
}

template <class Slot, std::size_t Count>
const Slot* Ring<Slot, Count>::front() noexcept {
    return ahead(0);
}

template <class Slot, std::size_t Count>
void Ring<Slot, Count>::pop() noexcept {
    const std::uint64_t position = reader_.freed.load(std::memory_order_relaxed);
    DARKSTAR_ASSERT(position != reader_.written_seen);
    reader_.freed.store(position + 1, std::memory_order_release);
}

template <class Slot, std::size_t Count>
const Slot* Ring<Slot, Count>::ahead(std::size_t count) noexcept {
    const std::uint64_t position = reader_.freed.load(std::memory_order_relaxed) + count;
    if (position >= reader_.written_seen) {
        reader_.written_seen = writer_.written.load(std::memory_order_acquire);
        if (position >= reader_.written_seen) {
            return nullptr;
        }
    }
    return &slot_at(position);
}

}  // namespace darkstar::core
