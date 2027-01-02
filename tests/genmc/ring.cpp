// Checked by GenMC, which runs every order the C++ memory model allows (scripts/check_ring_orders.sh).
// It reports a data race on a slot by itself, and the asserts catch a lost, repeated or torn one
#include "darkstar/core/Ring.h"

#include <cassert>
#include <cstdint>
#include <pthread.h>

namespace {

struct Slot {
    std::uint32_t number;
    std::uint32_t twice;
};

constexpr std::uint32_t tries = 4;

darkstar::core::Ring<Slot, 2> ring;
std::uint32_t pushed = 0;
std::uint32_t taken = 0;

void check(const Slot& slot, std::uint32_t number) {
    assert(slot.number == number && slot.twice == 2 * number);
}

void try_to_take() {
    if (const Slot* const slot = ring.front()) {
        check(*slot, taken);
        if (const Slot* const next = ring.ahead(1)) {
            check(*next, taken + 1);
        }
        ring.pop();
        ++taken;
    }
}

void* write(void*) {
    for (std::uint32_t i = 0; i < tries; ++i) {
        // Only the last try asks for room first, which leaves push to find it in the others
        const bool has_room = i + 1 == tries && ring.has_room(1);
        const bool took = ring.push(Slot{pushed, 2 * pushed});
        assert(took || !has_room);
        pushed += took ? 1 : 0;
    }
    return nullptr;
}

void* read(void*) {
    for (std::uint32_t i = 0; i < tries; ++i) {
        try_to_take();
    }
    return nullptr;
}

}  // namespace

int main() {
    pthread_t writer;
    pthread_t reader;
    pthread_create(&writer, nullptr, write, nullptr);
    pthread_create(&reader, nullptr, read, nullptr);
    pthread_join(writer, nullptr);
    pthread_join(reader, nullptr);
    // At most the ring's two slots are left, and then every slot pushed has been taken
    try_to_take();
    try_to_take();
    assert(taken == pushed && pushed >= 2);
    return 0;
}
