#pragma once

#include <cstddef>
#include <memory>
#include <span>

namespace darkstar::platform {

// Zeroed memory on 2 MiB pages where the kernel has them, all of it present before first use
class Memory {
public:
    Memory(Memory&& other) noexcept;
    Memory& operator=(Memory&& other) noexcept;
    Memory(const Memory&) = delete;
    Memory& operator=(const Memory&) = delete;
    ~Memory() = default;

    [[nodiscard]] std::span<std::byte> bytes() const noexcept { return bytes_; }

private:
    friend class Machine;
    struct Unmap {
        std::size_t length;
        void operator()(std::byte* first) const noexcept;
    };
    using Mapping = std::unique_ptr<std::byte, Unmap>;
    Memory(Mapping mapping, std::span<std::byte> bytes) noexcept;

    Mapping mapping_;
    std::span<std::byte> bytes_;
};

}  // namespace darkstar::platform
