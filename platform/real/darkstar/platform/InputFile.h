#pragma once

#include "darkstar/platform/Error.h"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>

namespace darkstar::platform {

// A file this program only reads. A read can block in the kernel, as File's can
class InputFile {
public:
    InputFile(InputFile&& other) noexcept;
    InputFile& operator=(InputFile&& other) noexcept;
    InputFile(const InputFile&) = delete;
    InputFile& operator=(const InputFile&) = delete;
    ~InputFile();

    // Its size when it was opened
    [[nodiscard]] std::uint64_t size() const noexcept { return size_; }
    // Returns fewer than out.size() bytes only at end of file
    [[nodiscard]] std::expected<std::size_t, Error> read(std::uint64_t offset,
                                                         std::span<std::byte> out) const noexcept;

private:
    friend class Machine;
    explicit InputFile(int fd) noexcept : fd_(fd) {}

    std::uint64_t size_ = 0;
    int fd_ = -1;
};

}  // namespace darkstar::platform
