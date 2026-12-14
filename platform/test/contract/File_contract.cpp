// The seam's contract, built against each platform: files.
#include "darkstar/platform/Machine.h"
#include "darkstar/platform/Runner.h"
#include "darkstar/testkit/Cores.h"
#include "darkstar/testkit/RunProgram.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace darkstar::platform {
namespace {

struct PathConfig {
    std::string path;
};

constexpr int took_too_long = 21;

std::vector<std::byte> pattern(std::size_t size, std::uint64_t start) {
    std::vector<std::byte> out(size);
    for (std::size_t i = 0; i < size; ++i) {
        out[i] = static_cast<std::byte>((start + i) * 7 & 0xFF);
    }
    return out;
}

// Appends 1,000 records of 1 to 4,096 bytes, then reads the whole file back in order.
struct InOrder {
    Program& program;
    File file;
    StepResult step() {
        std::vector<std::byte> all;
        for (std::uint64_t i = 0; i < 1000; ++i) {
            const auto bytes = pattern(1 + (i * 37) % 4096, i);
            if (!file.append(bytes)) {
                program.stop(10);
                return {StepResult::Kind::idle, 0};
            }
            all.insert(all.end(), bytes.begin(), bytes.end());
        }
        std::vector<std::byte> back(all.size() + 16);
        auto n = file.read(0, back);
        back.resize(n ? *n : 0);
        program.stop(back == all && file.appended() == all.size() ? 0 : 11);
        return {StepResult::Kind::idle, 0};
    }
};

std::expected<void, Error> assemble_in_order(Machine& machine, Runner& runner,
                                             const PathConfig& config) {
    auto file = machine.open_file(config.path, false);
    if (!file) {
        return std::unexpected(file.error());
    }
    runner.emplace<InOrder>(Placement::off_path, testkit::first_allowed_core(), runner.program(),
                            std::move(*file));
    return {};
}

TEST(FileContract, AppendedBytesReadBackInOrder) {
    EXPECT_EQ(testkit::run_program(assemble_in_order, PathConfig{testkit::scratch_path("order")}), 0);
}

// Appends, starts a flush, and waits without blocking until durable() reaches appended().
struct Flusher {
    Clock& clock;
    Program& program;
    File file;
    Ticks deadline = 0;
    StepResult step() {
        if (deadline == 0) {
            deadline = clock.now() + 5 * clock.ticks_per_second();
            if (!file.append(pattern(4096, 1))) {
                program.stop(10);
                return {StepResult::Kind::idle, 0};
            }
            file.start_flush();
        }
        auto durable = file.durable();
        if (!durable) {
            program.stop(11);
        } else if (*durable == file.appended()) {
            program.stop(0);
        } else if (clock.now() > deadline) {
            program.stop(took_too_long);
        }
        return {StepResult::Kind::idle, 0};
    }
};

std::expected<void, Error> assemble_flusher(Machine& machine, Runner& runner,
                                            const PathConfig& config) {
    auto file = machine.open_file(config.path, false);
    if (!file) {
        return std::unexpected(file.error());
    }
    runner.emplace<Flusher>(Placement::off_path, testkit::first_allowed_core(), machine.clock(),
                            runner.program(), std::move(*file));
    return {};
}

TEST(FileContract, DurableReachesAppendedAfterFlush) {
    EXPECT_EQ(testkit::run_program(assemble_flusher, PathConfig{testkit::scratch_path("flush")}), 0);
}

// Writes 100 bytes and flushes them, closes the file, then reopens it without truncating:
// the old bytes stay, appended() counts them, and durable() starts at 0 for the new handle.
struct Reopener {
    Machine& machine;
    Program& program;
    std::string path;
    std::optional<File> file{};
    int phase = 0;
    StepResult step() {
        if (phase == 0) {
            auto opened = machine.open_file(path, false);
            if (!opened) {
                program.stop(14);
                return {StepResult::Kind::idle, 0};
            }
            file = std::move(*opened);
            if (!file->append(pattern(100, 0))) {
                program.stop(10);
                return {StepResult::Kind::idle, 0};
            }
            file->start_flush();
            phase = 1;
        } else if (phase == 1 && file && file->durable().value_or(0) == 100) {
            file.reset();
            auto again = machine.open_file(path, false);
            if (!again || again->appended() != 100 || !again->durable() || *again->durable() != 0) {
                program.stop(11);
                return {StepResult::Kind::idle, 0};
            }
            file = std::move(*again);
            if (!file->append(pattern(10, 100)) || file->appended() != 110) {
                program.stop(12);
                return {StepResult::Kind::idle, 0};
            }
            std::vector<std::byte> back(200);
            auto n = file->read(0, back);
            back.resize(n ? *n : 0);
            if (back != pattern(110, 0)) {
                program.stop(13);
                return {StepResult::Kind::idle, 0};
            }
            file->start_flush();
            phase = 2;
        } else if (phase == 2 && file && file->durable().value_or(0) == 110) {
            program.stop(0);
        }
        return {StepResult::Kind::idle, 0};
    }
};

std::expected<void, Error> assemble_reopener(Machine& machine, Runner& runner,
                                             const PathConfig& config) {
    runner.emplace<Reopener>(Placement::off_path, testkit::first_allowed_core(), machine,
                             runner.program(), config.path);
    return {};
}

TEST(FileContract, ReopenKeepsOldBytes) {
    EXPECT_EQ(testkit::run_program(assemble_reopener, PathConfig{testkit::scratch_path("reopen")}), 0);
}

// Opens an existing file with truncate: it is empty.
struct Truncator {
    Machine& machine;
    Program& program;
    std::string path;
    StepResult step() {
        {
            auto first = machine.open_file(path, false);
            if (!first || !first->append(pattern(500, 0))) {
                program.stop(10);
                return {StepResult::Kind::idle, 0};
            }
        }
        auto again = machine.open_file(path, true);
        std::vector<std::byte> back(64);
        auto n = again ? again->read(0, back) : std::expected<std::size_t, Error>(0);
        program.stop(again && again->appended() == 0 && n && *n == 0 ? 0 : 11);
        return {StepResult::Kind::idle, 0};
    }
};

std::expected<void, Error> assemble_truncator(Machine& machine, Runner& runner,
                                              const PathConfig& config) {
    runner.emplace<Truncator>(Placement::off_path, testkit::first_allowed_core(), machine,
                              runner.program(), config.path);
    return {};
}

TEST(FileContract, TruncateEmptiesTheFile) {
    EXPECT_EQ(testkit::run_program(assemble_truncator, PathConfig{testkit::scratch_path("trunc")}), 0);
}

}  // namespace
}  // namespace darkstar::platform
