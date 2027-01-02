#include "darkstar/platform/Memory.h"

#include "darkstar/platform/Machine.h"

#include <cstdint>
#include <limits>
#include <new>
#include <sys/mman.h>
#include <utility>

namespace darkstar::platform {

void Memory::Unmap::operator()(std::byte* first) const noexcept { munmap(first, length); }

Memory::Memory(Mapping mapping, std::span<std::byte> bytes) noexcept
    : mapping_(std::move(mapping)), bytes_(bytes) {}

Memory::Memory(Memory&& other) noexcept
    : mapping_(std::move(other.mapping_)), bytes_(std::exchange(other.bytes_, {})) {}

Memory& Memory::operator=(Memory&& other) noexcept {
    mapping_ = std::move(other.mapping_);
    bytes_ = std::exchange(other.bytes_, {});
    return *this;
}

Memory Machine::memory(std::size_t bytes) const {
    constexpr std::size_t huge_page = std::size_t{2} << 20;
    if (bytes == 0) {
        return Memory(Memory::Mapping(nullptr, Memory::Unmap{0}), {});
    }
    if (bytes > static_cast<std::size_t>(std::numeric_limits<std::ptrdiff_t>::max())) {
        throw std::bad_alloc();
    }
    const std::size_t rounded = (bytes + huge_page - 1) / huge_page * huge_page;
    // One huge page more than needed, because mmap aligns to 4 KiB. The spare is never touched
    const std::size_t length = rounded + huge_page;
    void* const mapped =
        mmap(nullptr, length, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (mapped == MAP_FAILED) {
        throw std::bad_alloc();
    }
    auto* const base = static_cast<std::byte*>(mapped);
    Memory::Mapping mapping(base, Memory::Unmap{length});
    const std::size_t past = reinterpret_cast<std::uintptr_t>(base) % huge_page;
    std::byte* const first = base + (past == 0 ? 0 : huge_page - past);
    // Only advice, since small pages work too, just slower
    madvise(first, rounded, MADV_HUGEPAGE);
    if (madvise(first, rounded, MADV_POPULATE_WRITE) != 0) {
        throw std::bad_alloc();
    }
    return Memory(std::move(mapping), {first, bytes});
}

}  // namespace darkstar::platform
