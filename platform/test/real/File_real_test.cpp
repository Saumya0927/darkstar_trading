// Linked with -Wl,--wrap=fdatasync -Wl,--wrap=fsync, so the test can fail a flush and count syncs.
#include "darkstar/platform/File.h"
#include "darkstar/platform/Machine.h"
#include "darkstar/testkit/ScratchDir.h"

#include <gtest/gtest.h>

#include <array>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <filesystem>
#include <cstdlib>
#include <string>
#include <sys/resource.h>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>
#include <vector>

// The linker's --wrap names these; they cannot be renamed.
extern "C" int __real_fdatasync(int fd);  // NOLINT(bugprone-reserved-identifier)
extern "C" int __real_fsync(int fd);      // NOLINT(bugprone-reserved-identifier)

namespace {
std::atomic<int> fail_next_fdatasync{0};
std::atomic<int> directory_fsyncs{0};
std::atomic<int> fdatasyncs{0};
}  // namespace

extern "C" int __wrap_fdatasync(int fd) {  // NOLINT(bugprone-reserved-identifier)
    fdatasyncs.fetch_add(1);
    if (fail_next_fdatasync.exchange(0) != 0) {
        errno = EIO;
        return -1;
    }
    return __real_fdatasync(fd);
}

extern "C" int __wrap_fsync(int fd) {  // NOLINT(bugprone-reserved-identifier)
    struct stat st {};
    if (fstat(fd, &st) == 0 && S_ISDIR(st.st_mode)) {
        directory_fsyncs.fetch_add(1);
    }
    return __real_fsync(fd);
}

namespace darkstar::platform {
namespace {

std::vector<std::byte> bytes(std::size_t n, std::uint8_t first = 0) {
    std::vector<std::byte> out(n);
    for (std::size_t i = 0; i < n; ++i) {
        out[i] = static_cast<std::byte>(static_cast<std::uint8_t>(first + i));
    }
    return out;
}

// Polls durable() until it reaches want or reports an error, for at most 5 s.
std::expected<std::uint64_t, Error> wait_durable(const File& file, std::uint64_t want) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (std::chrono::steady_clock::now() < deadline) {
        auto d = file.durable();
        if (!d || *d >= want) {
            return d;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return file.durable();
}

TEST(FileReal, FailedFlushSticks) {
    Machine machine{CorePlan{}};
    const testkit::ScratchDir dir("darkstar-file");
    auto file = machine.open_file(dir.file("journal"), false);
    ASSERT_TRUE(file);
    ASSERT_TRUE(file->append(bytes(100)));
    EXPECT_EQ(*file->durable(), 0U);
    fail_next_fdatasync.store(1);
    file->start_flush();
    auto failed = wait_durable(*file, 100);
    ASSERT_FALSE(failed);
    EXPECT_EQ(failed.error().kind, Error::Kind::io);
    EXPECT_EQ(failed.error().operation, Error::Operation::flush);
    EXPECT_EQ(failed.error().system, EIO);

    ASSERT_TRUE(file->append(bytes(50, 100)));
    file->start_flush();
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    EXPECT_FALSE(file->durable());
    std::vector<std::byte> back(200);
    auto n = file->read(0, back);
    ASSERT_TRUE(n);
    ASSERT_EQ(*n, 150U);
    back.resize(150);
    EXPECT_EQ(back, bytes(150));
}

// Every handle syncs its parent directory once, before its first durable length: a file created
// by a process that crashed before flushing has a directory entry nobody synced (fsync(2)).
TEST(FileReal, EveryHandleSyncsItsDirectoryBeforeItsFirstDurable) {
    const testkit::ScratchDir dir("darkstar-file");
    const std::string path = dir.file("journal");
    for (int handle = 0; handle < 2; ++handle) {
        Machine machine{CorePlan{}};
        const int before = directory_fsyncs.load();
        auto file = machine.open_file(path, false);
        ASSERT_TRUE(file);
        const std::uint64_t start = file->appended();
        ASSERT_TRUE(file->append(bytes(64)));
        file->start_flush();
        ASSERT_EQ(*wait_durable(*file, start + 64), start + 64);
        EXPECT_EQ(directory_fsyncs.load() - before, 1) << "handle " << handle;
        ASSERT_TRUE(file->append(bytes(64)));
        file->start_flush();
        ASSERT_EQ(*wait_durable(*file, start + 128), start + 128);
        EXPECT_EQ(directory_fsyncs.load() - before, 1) << "handle " << handle;
    }
}

// A flush with nothing new still syncs: after a truncation that is what makes the empty file durable.
TEST(FileReal, FlushOfNothingStillSyncs) {
    const testkit::ScratchDir dir("darkstar-file");
    const std::string path = dir.file("truncated");
    {
        Machine machine{CorePlan{}};
        auto file = machine.open_file(path, false);
        ASSERT_TRUE(file && file->append(bytes(100)));
    }
    Machine machine{CorePlan{}};
    auto file = machine.open_file(path, true);
    ASSERT_TRUE(file);
    const int before = fdatasyncs.load();
    file->start_flush();
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (fdatasyncs.load() == before && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_GT(fdatasyncs.load(), before);
}

// What happens when appends cross the file size limit, as an exit code: 0 when as specified.
int append_past_the_size_limit(const std::string& path) {
    std::signal(SIGXFSZ, SIG_IGN);
    rlimit limit{4096, 4096};
    setrlimit(RLIMIT_FSIZE, &limit);
    Machine machine{CorePlan{}};
    auto file = machine.open_file(path, false);
    if (!file || !file->append(bytes(3000))) {
        return 10;
    }
    auto crossing = file->append(bytes(3000));
    if (crossing || crossing.error().operation != Error::Operation::append ||
        crossing.error().kind != Error::Kind::io || crossing.error().system != EFBIG) {
        return 11;
    }
    if (file->append(bytes(10))) {
        return 12;
    }
    return file->appended() == 3000 ? 0 : 13;
}

// Runs in the death test's child, which re-runs the test body and so made its own folder:
// remove it before _exit, which skips destructors.
[[noreturn]] void child_appends_past_the_size_limit(const std::string& path) {
    const int code = append_past_the_size_limit(path);
    std::error_code ignored;
    std::filesystem::remove_all(std::filesystem::path(path).parent_path(), ignored);
    _exit(code);
}

TEST(FileReal, AppendAfterFailureFails) {
    GTEST_FLAG_SET(death_test_style, "threadsafe");
    const testkit::ScratchDir dir("darkstar-file");
    const std::string path = dir.file("limited");
    EXPECT_EXIT(child_appends_past_the_size_limit(path), testing::ExitedWithCode(0), "");
}

TEST(FileReal, MovedFileKeepsItsHelper) {
    Machine machine{CorePlan{}};
    const testkit::ScratchDir dir("darkstar-file");
    auto opened = machine.open_file(dir.file("moved"), false);
    ASSERT_TRUE(opened);
    File first = std::move(*opened);
    ASSERT_TRUE(first.append(bytes(4096)));
    first.start_flush();
    File second = std::move(first);
    auto d = wait_durable(second, 4096);
    ASSERT_TRUE(d);
    EXPECT_EQ(*d, 4096U);
}

// Using a moved-from File is a bug, but it must never write into the file the other handle owns.
TEST(FileReal, MovedFromFileWritesNothing) {
    Machine machine{CorePlan{}};
    const testkit::ScratchDir dir("darkstar-file");
    auto opened = machine.open_file(dir.file("moved-from"), false);
    ASSERT_TRUE(opened);
    File first = std::move(*opened);
    File second = std::move(first);
    EXPECT_FALSE(first.append(bytes(10)));  // NOLINT(bugprone-use-after-move,clang-analyzer-cplusplus.Move): the point of the test
    std::array<std::byte, 16> out{};
    const auto n = second.read(0, out);
    ASSERT_TRUE(n);
    EXPECT_EQ(*n, 0U);
    EXPECT_EQ(second.appended(), 0U);
}

// A file open_file created and then could not hand out is removed again: here the folder lets a
// file be created but not the folder itself be opened for reading, so the directory sync fails.
TEST(FileReal, FailedOpenRemovesTheFileItCreated) {
    if (geteuid() == 0) {
        GTEST_SKIP() << "root ignores the folder's permissions";
    }
    const testkit::ScratchDir dir("darkstar-file");
    const std::string folder = dir.file("write-only");
    ASSERT_EQ(mkdir(folder.c_str(), 0300), 0);
    Machine machine{CorePlan{}};
    const auto opened = machine.open_file(folder + "/journal", false);
    EXPECT_FALSE(opened);
    struct stat st {};
    EXPECT_NE(stat((folder + "/journal").c_str(), &st), 0) << "the created file was left behind";
    chmod(folder.c_str(), 0700);
}

// Opening with truncation that then fails must leave the existing file as it was: here the helper
// thread cannot be pinned to a core that does not exist, after the file was already opened.
TEST(FileReal, FailedTruncatingOpenKeepsTheFile) {
    const testkit::ScratchDir dir("darkstar-file");
    const std::string path = dir.file("journal");
    {
        Machine machine{CorePlan{}};
        auto file = machine.open_file(path, false);
        ASSERT_TRUE(file && file->append(bytes(1000)));
    }
    Machine machine{CorePlan{{1000}}};
    EXPECT_FALSE(machine.open_file(path, true));
    EXPECT_EQ(std::filesystem::file_size(path), 1000U);
}

}  // namespace
}  // namespace darkstar::platform
