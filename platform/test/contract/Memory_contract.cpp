// Built and run against both the real and the simulated seam
#include "darkstar/platform/Machine.h"
#include "darkstar/platform/Runner.h"
#include "darkstar/testkit/RunProgram.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <span>
#include <utility>

namespace darkstar::platform {
namespace {

// Memory needs no running program, only a machine, so the body runs while one is assembled
void with_machine(const std::function<void(Machine&)>& body) {
    const int code = testkit::run_assembled(
        [&](Machine& machine, Runner&) -> std::expected<void, Error> {
            body(machine);
            return std::unexpected(Error{Error::Kind::invalid, Error::Operation::open, 0});
        },
        {});
    EXPECT_EQ(code, 101);
}

TEST(MemoryContract, IsZeroedAlignedAndWritableToItsLastByte) {
    with_machine([](Machine& machine) {
        for (const std::size_t size :
             {std::size_t{1}, std::size_t{4'097}, std::size_t{2} << 20, (std::size_t{4} << 20) + 1}) {
            const Memory memory = machine.memory(size);
            const std::span<std::byte> bytes = memory.bytes();
            ASSERT_EQ(bytes.size(), size);
            EXPECT_EQ(reinterpret_cast<std::uintptr_t>(bytes.data()) % 128, 0U);
            EXPECT_TRUE(std::ranges::all_of(bytes, [](std::byte b) { return b == std::byte{0}; }));
            std::ranges::fill(bytes, std::byte{0xAB});
            EXPECT_EQ(bytes.back(), std::byte{0xAB});
        }
    });
}

TEST(MemoryContract, NoneIsEmpty) {
    with_machine([](Machine& machine) { EXPECT_TRUE(machine.memory(0).bytes().empty()); });
}

TEST(MemoryContract, MoveLeavesTheSourceEmpty) {
    with_machine([](Machine& machine) {
        Memory first = machine.memory(1'000);
        first.bytes().front() = std::byte{1};
        const std::byte* const where = first.bytes().data();
        Memory second = std::move(first);
        EXPECT_TRUE(first.bytes().empty());  // NOLINT(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
        EXPECT_EQ(second.bytes().data(), where);
        EXPECT_EQ(second.bytes().size(), 1'000U);

        Memory third = machine.memory(10);
        third = std::move(second);
        EXPECT_TRUE(second.bytes().empty());  // NOLINT(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
        EXPECT_EQ(third.bytes().data(), where);
        EXPECT_EQ(third.bytes().front(), std::byte{1});
    });
}

}  // namespace
}  // namespace darkstar::platform
