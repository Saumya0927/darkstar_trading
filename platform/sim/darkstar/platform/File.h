#pragma once

#include "darkstar/platform/Error.h"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>

namespace darkstar::platform {

namespace detail {
class WorldState;
}

class File {
public:
    File(File&& other) noexcept;
    File& operator=(File&& other) noexcept;
    File(const File&) = delete;
    File& operator=(const File&) = delete;
    ~File();

    [[nodiscard]] std::expected<void, Error> append(std::span<const std::byte> bytes) noexcept;
    [[nodiscard]] std::uint64_t appended() const noexcept;
    void start_flush() noexcept;
    [[nodiscard]] std::expected<std::uint64_t, Error> durable() const noexcept;
    [[nodiscard]] std::expected<std::size_t, Error> read(std::uint64_t offset,
                                                         std::span<std::byte> out) const noexcept;

private:
    friend class Machine;
    friend class detail::WorldState;
    File(detail::WorldState& world, std::uint64_t id, std::uint64_t size_at_open) noexcept
        : world_(&world), id_(id), appended_(size_at_open) {}

    detail::WorldState* world_ = nullptr;
    std::uint64_t id_ = 0;  // 0: moved from
    std::uint64_t appended_ = 0;
    std::optional<Error> failure_;
};

}  // namespace darkstar::platform
