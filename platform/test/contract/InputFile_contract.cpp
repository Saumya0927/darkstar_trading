// Built and run against both the real and the simulated seam
#include "darkstar/platform/Machine.h"
#include "darkstar/platform/Runner.h"
#include "darkstar/testkit/Cores.h"
#include "darkstar/testkit/RunProgram.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <expected>
#include <functional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace darkstar::platform {
namespace {

std::vector<std::byte> pattern(std::size_t size) {
    std::vector<std::byte> out(size);
    for (std::size_t i = 0; i < size; ++i) {
        out[i] = static_cast<std::byte>((i * 7 + i / 251) & 0xFF);
    }
    return out;
}

// Runs the body once as a program's only step
struct Once {
    Machine& machine;
    Program& program;
    std::function<void(Machine&)> body;
    StepResult step() {
        body(machine);
        program.stop(0);
        return {StepResult::Kind::idle, 0};
    }
};

void run_once(std::function<void(Machine&)> body) {
    const int code = testkit::run_assembled(
        [&](Machine& machine, Runner& runner) -> std::expected<void, Error> {
            runner.emplace<Once>(Placement::off_path, testkit::first_allowed_core(), machine,
                                 runner.program(), body);
            return {};
        },
        {});
    EXPECT_EQ(code, 0);
}

void write_file(Machine& machine, const std::string& path, std::span<const std::byte> bytes) {
    auto file = machine.open_file(path, true);
    ASSERT_TRUE(file && file->append(bytes));
}

TEST(InputFileContract, MissingFileIsNotFoundAndNotCreated) {
    run_once([path = testkit::scratch_path("input_missing")](Machine& machine) {
        for (int i = 0; i < 2; ++i) {
            const auto missing = machine.open_input(path);
            ASSERT_FALSE(missing);
            EXPECT_EQ(missing.error().kind, Error::Kind::not_found);
            EXPECT_EQ(missing.error().operation, Error::Operation::open);
        }
    });
}

TEST(InputFileContract, SizeIsTheFilesSize) {
    run_once([path = testkit::scratch_path("input_size")](Machine& machine) {
        for (const std::size_t size : {std::size_t{0}, std::size_t{1}, std::size_t{300'000}}) {
            write_file(machine, path, pattern(size));
            const auto file = machine.open_input(path);
            ASSERT_TRUE(file);
            EXPECT_EQ(file->size(), size);
        }
    });
}

// The simulated disk keeps files in pieces of 256 KiB, and some ranges cross one
TEST(InputFileContract, ReadsAnyRange) {
    run_once([path = testkit::scratch_path("input_range")](Machine& machine) {
        const std::vector<std::byte> all = pattern(600'000);
        write_file(machine, path, all);
        const auto file = machine.open_input(path);
        ASSERT_TRUE(file);
        for (const auto& [offset, size] : std::vector<std::pair<std::size_t, std::size_t>>{
                 {0, 600'000}, {0, 1}, {599'999, 1}, {262'143, 2}, {100'000, 400'000}, {5, 0}}) {
            std::vector<std::byte> out(size);
            const auto n = file->read(offset, out);
            ASSERT_TRUE(n);
            EXPECT_EQ(*n, size);
            EXPECT_TRUE(std::ranges::equal(out, std::span(all).subspan(offset, size))) << offset;
        }
    });
}

TEST(InputFileContract, ReadPastTheEndIsShort) {
    run_once([path = testkit::scratch_path("input_end")](Machine& machine) {
        const std::vector<std::byte> all = pattern(1'000);
        write_file(machine, path, all);
        const auto file = machine.open_input(path);
        ASSERT_TRUE(file);
        std::vector<std::byte> out(100, std::byte{0xEE});
        EXPECT_EQ(file->read(990, out).value_or(99), 10U);
        EXPECT_TRUE(std::ranges::equal(std::span(out).first(10), std::span(all).last(10)));
        EXPECT_EQ(out[10], std::byte{0xEE});
        EXPECT_EQ(file->read(1'000, out).value_or(99), 0U);
        EXPECT_EQ(file->read(5'000, out).value_or(99), 0U);
    });
}

TEST(InputFileContract, MovedFileStillReads) {
    run_once([path = testkit::scratch_path("input_move")](Machine& machine) {
        write_file(machine, path, pattern(10));
        write_file(machine, path + "2", pattern(20));
        auto first = machine.open_input(path);
        auto second = machine.open_input(path + "2");
        ASSERT_TRUE(first && second);
        InputFile moved = std::move(*first);
        EXPECT_EQ(moved.size(), 10U);
        moved = std::move(*second);
        EXPECT_EQ(moved.size(), 20U);
        std::vector<std::byte> out(64);
        EXPECT_EQ(moved.read(0, out).value_or(99), 20U);
    });
}

}  // namespace
}  // namespace darkstar::platform
