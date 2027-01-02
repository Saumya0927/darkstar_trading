#include "darkstar/platform/Memory.h"

#include "darkstar/platform/CacheLine.h"
#include "darkstar/platform/Machine.h"

#include <algorithm>
#include <new>
#include <utility>

namespace darkstar::platform {

namespace {
constexpr std::align_val_t alignment{no_false_sharing};
}

void Memory::Delete::operator()(std::byte* first) const noexcept {
    ::operator delete(first, alignment);
}

Memory::Memory(std::size_t bytes)
    : owner_(static_cast<std::byte*>(::operator new(bytes, alignment))), bytes_(owner_.get(), bytes) {
    std::ranges::fill(bytes_, std::byte{0});
}

Memory::Memory(Memory&& other) noexcept
    : owner_(std::move(other.owner_)), bytes_(std::exchange(other.bytes_, {})) {}

Memory& Memory::operator=(Memory&& other) noexcept {
    owner_ = std::move(other.owner_);
    bytes_ = std::exchange(other.bytes_, {});
    return *this;
}

Memory Machine::memory(std::size_t bytes) const { return Memory(bytes); }

}  // namespace darkstar::platform
