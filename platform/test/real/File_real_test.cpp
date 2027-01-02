// Linked with --wrap for fdatasync, fsync and fstat, so tests can fail them and count syncs.
#include "darkstar/platform/File.h"
#include "darkstar/platform/Machine.h"
#include "darkstar/testkit/ScratchDir.h"

#include <gtest/gtest.h>

#include <array>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <filesystem>
#include <iterator>
#include <string>
#include <sys/resource.h>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>
#include <utility>
#include <vector>

// Names fixed by the linker's --wrap.
extern "C" int __real_fdatasync(int fd);  // NOLINT(bugprone-reserved-identifier)
extern "C" int __real_fsync(int fd);      // NOLINT(bugprone-reserved-identifier)
extern "C" int __real_fstat(int fd, struct stat* st);  // NOLINT(bugprone-reserved-identifier)

namespace {
std::atomic<int> fail_next_fdatasync{0};
std::atomic<int> fail_next_fstat{0};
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

extern "C" int __wrap_fstat(int fd, struct stat* st) {  // NOLINT(bugprone-reserved-identifier)
    if (fail_next_fstat.exchange(0) != 0) {
        errno = EIO;
        return -1;
    }
    return __real_fstat(fd, st);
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

// Reopening syncs the directory too, since a creator that crashed may never have synced it.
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

// After a truncation, only this sync makes the empty file durable.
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

// Returns 0 if the append crossing the size limit and every later append fail.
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

// The death test's child made its own scratch folder, and _exit skips its destructor.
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

// Using a moved-from File is a bug, but it must not write to the new owner's file.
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

TEST(FileReal, FailedOpenRemovesTheFileItCreated) {
    if (geteuid() == 0) {
        GTEST_SKIP() << "root ignores the folder's permissions";
    }
    const testkit::ScratchDir dir("darkstar-file");
    const std::string folder = dir.file("write-only");
    // Mode 0300 lets open_file create the file but not open the folder to sync it.
    ASSERT_EQ(mkdir(folder.c_str(), 0300), 0);
    Machine machine{CorePlan{}};
    const auto opened = machine.open_file(folder + "/journal", false);
    EXPECT_FALSE(opened);
    struct stat st {};
    EXPECT_NE(stat((folder + "/journal").c_str(), &st), 0) << "the created file was left behind";
    chmod(folder.c_str(), 0700);
}

TEST(FileReal, FailedTruncatingOpenKeepsTheFile) {
    const testkit::ScratchDir dir("darkstar-file");
    const std::string path = dir.file("journal");
    {
        Machine machine{CorePlan{}};
        auto file = machine.open_file(path, false);
        ASSERT_TRUE(file && file->append(bytes(1000)));
    }
    // There is no core 1000, so pinning the helper thread fails after the file is open.
    Machine machine{CorePlan{{1000}}};
    EXPECT_FALSE(machine.open_file(path, true));
    EXPECT_EQ(std::filesystem::file_size(path), 1000U);
}

// open_file reads the file's size after opening it, so that read failing must not empty the file.
TEST(FileReal, FailedSizeReadKeepsTheFile) {
    const testkit::ScratchDir dir("darkstar-file");
    const std::string path = dir.file("journal");
    {
        Machine machine{CorePlan{}};
        auto file = machine.open_file(path, false);
        ASSERT_TRUE(file && file->append(bytes(1000)));
    }
    Machine machine{CorePlan{}};
    fail_next_fstat = 1;
    EXPECT_FALSE(machine.open_file(path, true));
    fail_next_fstat = 0;
    EXPECT_EQ(std::filesystem::file_size(path), 1000U);
}

int open_descriptors() {
    const std::filesystem::directory_iterator all("/proc/self/fd");
    return static_cast<int>(std::distance(begin(all), end(all)));
}

TEST(InputFileReal, FolderIsInvalid) {
    const testkit::ScratchDir dir("darkstar-input");
    const std::string folder = dir.file("folder");
    ASSERT_EQ(mkdir(folder.c_str(), 0700), 0);
    const Machine machine{CorePlan{}};
    const int before = open_descriptors();
    const auto opened = machine.open_input(folder);
    ASSERT_FALSE(opened);
    EXPECT_EQ(opened.error().kind, Error::Kind::invalid);
    EXPECT_EQ(open_descriptors(), before);
}

TEST(InputFileReal, FailedSizeReadClosesTheFile) {
    const testkit::ScratchDir dir("darkstar-input");
    const std::string path = dir.file("day");
    Machine machine{CorePlan{}};
    ASSERT_TRUE(machine.open_file(path, false));
    const int before = open_descriptors();
    fail_next_fstat = 1;
    const auto opened = machine.open_input(path);
    fail_next_fstat = 0;
    ASSERT_FALSE(opened);
    EXPECT_EQ(opened.error().kind, Error::Kind::io);
    EXPECT_EQ(open_descriptors(), before);
}

TEST(InputFileReal, MovesAndDestructionCloseEachFileOnce) {
    const testkit::ScratchDir dir("darkstar-input");
    const std::string path = dir.file("day");
    Machine machine{CorePlan{}};
    ASSERT_TRUE(machine.open_file(path, false));
    const int before = open_descriptors();
    {
        auto first = machine.open_input(path);
        auto second = machine.open_input(path);
        ASSERT_TRUE(first && second);
        EXPECT_EQ(open_descriptors(), before + 2);
        *first = std::move(*second);
        EXPECT_EQ(open_descriptors(), before + 1);
        const InputFile last = std::move(*first);
        EXPECT_EQ(open_descriptors(), before + 1);
        std::array<std::byte, 1> out{};
        const auto gone = first->read(0, out);  // NOLINT(bugprone-use-after-move)
        ASSERT_FALSE(gone);
        EXPECT_EQ(gone.error().kind, Error::Kind::closed);
    }
    EXPECT_EQ(open_descriptors(), before);
}

}  // namespace
}  // namespace darkstar::platform
