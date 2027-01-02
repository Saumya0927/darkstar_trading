#pragma once

#include <cstddef>
#include <memory>
#include <span>

namespace darkstar::platform {

// From the heap at its exact size, so AddressSanitizer sees a write past the end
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
    struct Delete {
        void operator()(std::byte* first) const noexcept;
    };
    explicit Memory(std::size_t bytes);

    std::unique_ptr<std::byte, Delete> owner_;
    std::span<std::byte> bytes_;
};

}  // namespace darkstar::platform
