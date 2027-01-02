// Passes numbered slots between two threads, for the real and the kernel tests
#pragma once

#include "darkstar/core/Ring.h"
#include "darkstar/testkit/TwoThreads.h"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace darkstar::core {

struct alignas(64) NumberedSlot {
    std::array<std::uint64_t, 8> words;
};

// Every word depends on the slot's number, which makes a half written slot show
inline constexpr std::uint64_t word(std::uint64_t number, std::size_t i) {
    return (number + 1) * (2 * i + 1);
}

inline NumberedSlot numbered(std::uint64_t number) {
    NumberedSlot slot{};
    for (std::size_t i = 0; i < slot.words.size(); ++i) {
        slot.words[i] = word(number, i);
    }
    return slot;
}

inline bool is_numbered(const NumberedSlot& slot, std::uint64_t number) {
    bool same = true;
    for (std::size_t i = 0; i < slot.words.size(); ++i) {
        same = same && slot.words[i] == word(number, i);
    }
    return same;
}

// Passes total slots through the ring and returns how many arrived whole and in order
inline std::uint64_t pass(Ring<NumberedSlot>& ring, std::uint64_t total, std::size_t look,
                          int writer_core = testkit::any_core, int reader_core = testkit::any_core) {
    std::atomic<bool> failed{false};
    std::uint64_t arrived = 0;
    const auto write = [&] {
        testkit::Patience patience(failed);
        for (std::uint64_t i = 0; i < total; ++i) {
            const NumberedSlot slot = numbered(i);
            while (!ring.push(slot)) {
                if (!patience.wait()) {
                    return;
                }
            }
            patience.moved();
        }
    };
    const auto read = [&] {
        testkit::Patience patience(failed);
        while (arrived < total) {
            const NumberedSlot* const slot = ring.front();
            if (slot == nullptr) {
                if (!patience.wait()) {
                    return;
                }
                continue;
            }
            patience.moved();
            const NumberedSlot* const later = ring.ahead(look);
            if (!is_numbered(*slot, arrived) ||
                (later != nullptr && !is_numbered(*later, arrived + look))) {
                failed = true;
                return;
            }
            ring.pop();
            ++arrived;
        }
    };
    testkit::run_two_threads(write, read, writer_core, reader_core);
    return arrived;
}

}  // namespace darkstar::core
