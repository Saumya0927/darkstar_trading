// The event log's file sink, which writes real files: a testkit test, outside the simulation's
// layer rules.
#include "darkstar/platform/EventLog.h"
#include "darkstar/testkit/RunWorld.h"
#include "darkstar/testkit/ScratchDir.h"

#include <gtest/gtest.h>

#include <array>
#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <sys/resource.h>
#include <vector>

namespace darkstar::testkit {
namespace {

using platform::EventLog;
using platform::EventRecord;

EventRecord numbered(std::int64_t n) {
    EventRecord r{};
    r.time_ns = n;
    r.detail = static_cast<std::uint32_t>(n * 7);
    return r;
}

// The records read back are numbered first, first + 1, and so on, `count` of them.
void expect_numbered(const std::vector<EventRecord>& records, std::int64_t first, std::size_t count) {
    ASSERT_EQ(records.size(), count);
    for (std::size_t i = 0; i < count; ++i) {
        const std::int64_t n = first + static_cast<std::int64_t>(i);
        ASSERT_EQ(records[i].time_ns, n) << "record " << i;
        ASSERT_EQ(records[i].detail, static_cast<std::uint32_t>(n * 7)) << "record " << i;
    }
}

void append_numbered(EventLog& log, std::int64_t count) {
    for (std::int64_t n = 0; n < count; ++n) {
        log.append(numbered(n));
    }
}

// A log shorter than the sink's bound is kept whole, and its file is no longer than it needs.
TEST(EventLog, FileSinkWritesEveryRecord) {
    const ScratchDir dir("darkstar-sink");
    const std::string path = dir.file("log.bin");
    {
        FileSink sink(path);
        EventLog log;
        log.configure(100, &sink);
        append_numbered(log, 1000);
        log.finish();
    }
    const auto records = read_event_log(path);
    ASSERT_TRUE(records) << records.error();
    expect_numbered(*records, 0, 1000);
    EXPECT_EQ(std::filesystem::file_size(path), 32U + 1000U * 32);
}

// A longer log keeps only the most recent records, oldest first.
TEST(EventLog, FileSinkKeepsTheMostRecentInOrder) {
    const ScratchDir dir("darkstar-sink");
    const std::string path = dir.file("log.bin");
    {
        FileSink sink(path, 100);
        EventLog log;
        log.configure(16, &sink);
        append_numbered(log, 250);
        log.finish();
    }
    const auto records = read_event_log(path);
    ASSERT_TRUE(records) << records.error();
    expect_numbered(*records, 150, 100);
}

// A process killed while copying records has overwritten the slots after its newest counted record,
// the oldest its count still covers: the reader never returns them.
TEST(EventLog, FileSinkSkipsTheSlotsAnInterruptedCopyMayHaveHit) {
    const ScratchDir dir("darkstar-sink");
    const std::string path = dir.file("log.bin");
    {
        FileSink sink(path, 100);
        EventLog log;
        log.configure(16, &sink);
        append_numbered(log, 250);
        log.finish();
    }
    std::array<std::uint64_t, 3> header{};  // slots, records written, margin
    {
        std::fstream file(path, std::ios::binary | std::ios::in | std::ios::out);
        file.seekg(8);
        file.read(reinterpret_cast<char*>(header.data()), sizeof header);
        const auto [slots, written, margin] = header;
        ASSERT_GT(margin, 0U);
        const std::string hit(32, '\xFF');
        for (std::uint64_t k = written; k < written + margin; ++k) {
            file.seekp(static_cast<std::streamoff>(32 + (k % slots) * 32));
            file.write(hit.data(), static_cast<std::streamsize>(hit.size()));
        }
    }
    const auto records = read_event_log(path);
    ASSERT_TRUE(records) << records.error();
    expect_numbered(*records, 150, 100);
}

[[noreturn]] void crash_after_500(const std::string& path) {
    FileSink sink(path, 1000);
    EventLog log;
    log.configure(65'536, &sink);
    append_numbered(log, 500);
    std::abort();
}

// A run that dies still leaves every record the sink was handed: the file is mapped, so the records
// are the kernel's as soon as they are copied in.
TEST(EventLog, FileSinkKeepsItsRecordsThroughACrash) {
    const ScratchDir dir("darkstar-sink");
    const std::string path = dir.file("log.bin");
    EXPECT_EXIT(crash_after_500(path), testing::KilledBySignal(SIGABRT), "");
    const auto records = read_event_log(path);
    ASSERT_TRUE(records) << records.error();
    ASSERT_GE(records->size(), 500 - EventLog::sink_batch);
    expect_numbered(*records, 0, records->size());
}

[[noreturn]] void outgrow_the_file_limit(const std::string& path) {
    std::signal(SIGXFSZ, SIG_IGN);
    const rlimit limit{3U << 19, 3U << 19};  // 1.5 MiB: room for the first 32,768 records
    setrlimit(RLIMIT_FSIZE, &limit);
    {
        FileSink sink(path, 100'000);
        EventLog log;
        log.configure(100, &sink);
        append_numbered(log, 50'000);
        log.finish();
    }
    std::_Exit(0);  // nothing to flush: the report went to unbuffered stderr
}

// A file that cannot grow is reported once, and keeps the records that fit.
TEST(EventLog, FileSinkReportsAFileThatCannotGrow) {
    const ScratchDir dir("darkstar-sink");
    const std::string path = dir.file("log.bin");
    EXPECT_EXIT(outgrow_the_file_limit(path), testing::ExitedWithCode(0),
                "event log .*: cannot .*, the log is incomplete");
    const auto records = read_event_log(path);
    ASSERT_TRUE(records) << records.error();
    expect_numbered(*records, 0, 32'768);
}

// Writes `bytes` over the start of the file at `path`.
void overwrite(const std::string& path, const std::string& bytes) {
    std::fstream file(path, std::ios::binary | std::ios::in | std::ios::out);
    file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

// A file that is not a whole sink's log is refused, not read as records.
TEST(EventLog, ReadingSomethingElseIsAnError) {
    const ScratchDir dir("darkstar-sink");
    const auto log_of_ten = [&](const std::string& name) {
        const std::string path = dir.file(name);
        FileSink sink(path, 100);
        EventLog log;
        log.configure(16, &sink);
        append_numbered(log, 10);
        log.finish();
        return path;
    };
    EXPECT_FALSE(read_event_log(dir.file("missing.bin")));
    const std::string short_header = log_of_ten("short_header.bin");
    std::filesystem::resize_file(short_header, 8);
    EXPECT_FALSE(read_event_log(short_header));
    const std::string other = log_of_ten("other.bin");
    overwrite(other, "NOTALOG!");
    EXPECT_FALSE(read_event_log(other));
    const std::string no_capacity = log_of_ten("no_capacity.bin");
    overwrite(no_capacity, std::string("DSEVLOG1") + std::string(8, '\0'));
    EXPECT_FALSE(read_event_log(no_capacity));
    const std::string cut = log_of_ten("cut.bin");
    std::filesystem::resize_file(cut, 32 + 5 * 32);
    EXPECT_FALSE(read_event_log(cut));
    EXPECT_TRUE(read_event_log(log_of_ten("whole.bin")));
}

}  // namespace
}  // namespace darkstar::testkit
