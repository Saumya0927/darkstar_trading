#pragma once

#include "darkstar/platform/EventLog.h"
#include "darkstar/platform/World.h"

#include <cstdint>
#include <cstdio>
#include <expected>
#include <span>
#include <string>
#include <vector>

namespace darkstar::testkit {

// Runs the world with the hung step watchdog armed: if the world makes no progress for 10 s of
// real time, it prints "hung step: <machine/program/component>" and exits with code 3.
platform::RunResult run_world(platform::World& world);

// Keeps a run's most recent event records in a file: a 32 byte header, then a ring of 32 byte
// records. The file is mapped, so every record handed over survives the process dying.
class FileSink final : public platform::EventSink {
public:
    static constexpr std::uint64_t default_records = std::uint64_t{1} << 20;  // 32 MiB of records
    explicit FileSink(const std::string& path, std::uint64_t keep_records = default_records);
    FileSink(const FileSink&) = delete;
    FileSink& operator=(const FileSink&) = delete;
    ~FileSink();
    void write(std::span<const platform::EventRecord> records) override;

private:
    bool reserve(std::uint64_t slots) noexcept;
    void report(const char* what, int code) noexcept;

    int fd_ = -1;
    std::byte* map_ = nullptr;
    std::size_t map_size_ = 0;
    std::uint64_t slots_;  // the records kept, and the margin the reader skips
    std::uint64_t* count_ = nullptr;  // records written, in the mapped header
    std::uint64_t written_ = 0;  // every record handed over
    std::uint64_t next_slot_ = 0;
    std::uint64_t reserved_ = 0;  // slots the file has disk space for
    std::string path_;
    bool failed_ = false;  // reported once; the log on disk is then incomplete
};

// A FileSink's records, oldest first.
std::expected<std::vector<platform::EventRecord>, std::string> read_event_log(const std::string& path);

}  // namespace darkstar::testkit
