#pragma once

#include "darkstar/platform/Error.h"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>

namespace darkstar::platform {

namespace detail {
class WorldState;
struct DiskFile;
}

class InputFile {
public:
    InputFile(InputFile&& other) noexcept;
    InputFile& operator=(InputFile&& other) noexcept;
    InputFile(const InputFile&) = delete;
    InputFile& operator=(const InputFile&) = delete;
    ~InputFile() = default;

    [[nodiscard]] std::uint64_t size() const noexcept { return size_; }
    [[nodiscard]] std::expected<std::size_t, Error> read(std::uint64_t offset,
                                                         std::span<std::byte> out) const noexcept;

private:
    friend class Machine;
    InputFile(detail::WorldState& world, const detail::DiskFile& file) noexcept;

    detail::WorldState* world_;
    const detail::DiskFile* file_;  // null once moved from
    std::uint64_t size_;
};

}  // namespace darkstar::platform
