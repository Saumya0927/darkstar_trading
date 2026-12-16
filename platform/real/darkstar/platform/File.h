#pragma once

#include "darkstar/platform/Error.h"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <span>

namespace darkstar::platform {

// For off path components only, since append and read can block in the kernel.
class File {
public:
    File(File&& other) noexcept;
    File& operator=(File&& other) noexcept;
    File(const File&) = delete;
    File& operator=(const File&) = delete;
    ~File();

    // After a failure, every later append returns the same error.
    [[nodiscard]] std::expected<void, Error> append(std::span<const std::byte> bytes) noexcept;
    // Size at open plus every byte appended since.
    [[nodiscard]] std::uint64_t appended() const noexcept;
    // Asks the flush helper to make everything appended so far durable. Doesn't wait.
    void start_flush() noexcept;
    // Bytes known durable, or the error once a flush has failed.
    [[nodiscard]] std::expected<std::uint64_t, Error> durable() const noexcept;
    // Returns fewer than out.size() bytes only at end of file.
    [[nodiscard]] std::expected<std::size_t, Error> read(std::uint64_t offset,
                                                         std::span<std::byte> out) const noexcept;

    struct Shared;  // what the flush helper thread shares with the file

private:
    friend class Machine;
    File(std::unique_ptr<Shared> shared, std::uint64_t size_at_open) noexcept;

    // Behind a pointer, so moving the File never moves the atomics the helper uses.
    std::unique_ptr<Shared> shared_;
    int fd_ = -1;  // copy of shared_->fd, so append never touches the shared cache line
    std::uint64_t appended_ = 0;
    std::optional<Error> failure_;  // the append error every later append repeats
};

}  // namespace darkstar::platform
