#include "darkstar/platform/Machine.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <new>
#include <span>
#include <sys/mman.h>
#include <unistd.h>
#include <vector>

namespace darkstar::platform {
namespace {

constexpr std::size_t huge_page = std::size_t{2} << 20;

// A page first touched while trading would stop the thread as the kernel finds and clears it
TEST(MemoryReal, EveryPageIsPresentBeforeFirstUse) {
    const Machine machine{CorePlan{}};
    for (const std::size_t size : {std::size_t{100}, huge_page, 3 * huge_page + 1}) {
        const Memory memory = machine.memory(size);
        const std::span<std::byte> bytes = memory.bytes();
        ASSERT_EQ(reinterpret_cast<std::uintptr_t>(bytes.data()) % huge_page, 0U);
        const auto page = static_cast<std::size_t>(sysconf(_SC_PAGESIZE));
        std::vector<unsigned char> present((size + page - 1) / page);
        ASSERT_EQ(mincore(bytes.data(), size, present.data()), 0);
        EXPECT_TRUE(std::ranges::all_of(present, [](unsigned char p) { return (p & 1) != 0; })) << size;
    }
}

TEST(MemoryReal, GoesBackToTheKernel) {
    const Machine machine{CorePlan{}};
    const auto mapped = [](std::byte* first) {
        unsigned char present = 0;
        return mincore(first, 1, &present) == 0;
    };
    std::byte* first = nullptr;
    {
        Memory memory = machine.memory(huge_page);
        first = memory.bytes().data();
        EXPECT_TRUE(mapped(first));
        memory = machine.memory(3 * huge_page);
        EXPECT_FALSE(mapped(first)) << "assigning over it";
        first = memory.bytes().data();
    }
    EXPECT_FALSE(mapped(first)) << "destroying it";
}

TEST(MemoryReal, TooMuchThrows) {
    const Machine machine{CorePlan{}};
    for (const std::size_t size : {std::size_t{1} << 50, std::numeric_limits<std::size_t>::max()}) {
        EXPECT_THROW(static_cast<void>(machine.memory(size)), std::bad_alloc) << size;
    }
}

}  // namespace
}  // namespace darkstar::platform
