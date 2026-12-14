#pragma once

#include "darkstar/platform/Error.h"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <span>

namespace darkstar::platform {

// Off the hot path only so the kernel can hold a write or a read for a moment
class File {
public:
    File(File&& other) noexcept;
    File& operator=(File&& other) noexcept;
    File(const File&) = delete;
    File& operator=(const File&) = delete;
    ~File();

    // After a failure, every later append fails too.
    [[nodiscard]] std::expected<void, Error> append(std::span<const std::byte> bytes) noexcept;
    // The file's length: its size at open plus appends.
    [[nodiscard]] std::uint64_t appended() const noexcept;
    void start_flush() noexcept;  // make everything appended so far durable
    [[nodiscard]] std::expected<std::uint64_t, Error> durable() const noexcept;
    [[nodiscard]] std::expected<std::size_t, Error> read(std::uint64_t offset,
                                                         std::span<std::byte> out) const noexcept;

    struct Shared;  // what the flush helper thread shares with the file

private:
    friend class Machine;
    File(std::unique_ptr<Shared> shared, std::uint64_t size_at_open) noexcept;

    // Behind a pointer, so moving the File never moves the atomics the helper uses.
    std::unique_ptr<Shared> shared_;
    int fd_ = -1;  // a copy, so an append never touches the cache line the helper shares
    std::uint64_t appended_ = 0;
    std::optional<Error> failure_;  // the append error every later append repeats
};

}  // namespace darkstar::platform
