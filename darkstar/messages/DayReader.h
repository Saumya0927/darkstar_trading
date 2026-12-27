#pragma once

#include "darkstar/messages/Fields.h"

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <span>
#include <type_traits>

namespace darkstar::messages {

// Splits the day file's length prefixed messages out of chunks of any size from any source
class DayReader {
public:
    DayReader() = default;
    // A copy would move 64 KiB, and nothing needs two readers in the same place
    DayReader(const DayReader&) = delete;
    DayReader& operator=(const DayReader&) = delete;

    // on_message gets each whole message as a span valid only during the call
    template <class F>
        requires std::invocable<F&, std::span<const std::byte>>
    void feed(std::span<const std::byte> chunk, F&& on_message) noexcept(
        std::is_nothrow_invocable_v<F&, std::span<const std::byte>>);

    [[nodiscard]] std::uint64_t messages() const noexcept { return messages_; }
    // A zero length, which the day file never holds, stops the reader for good
    [[nodiscard]] bool failed() const noexcept { return failed_; }
    // Nonzero after the last chunk means the input ended inside a message
    [[nodiscard]] std::size_t pending() const noexcept { return held_; }

private:
    static constexpr BigEndian<std::uint16_t, 0> length{};

    // Moves bytes into the carry until the held message is whole and returns the rest of chunk
    [[nodiscard]] std::span<const std::byte> complete_held(
        std::span<const std::byte> chunk) noexcept;
    [[nodiscard]] bool held_is_whole() const noexcept;
    void hold(std::span<const std::byte> rest) noexcept;

    std::size_t held_ = 0;
    std::uint64_t messages_ = 0;
    bool failed_ = false;
    // The longest message and its length, the most a chunk's edge can cut
    std::array<std::byte, length.size + 65'535> carry_{};
};

template <class F>
    requires std::invocable<F&, std::span<const std::byte>>
void DayReader::feed(std::span<const std::byte> chunk, F&& on_message) noexcept(
    std::is_nothrow_invocable_v<F&, std::span<const std::byte>>) {
    if (failed_) {
        return;
    }
    if (held_ != 0) {
        chunk = complete_held(chunk);
        if (failed_ || !held_is_whole()) {
            return;
        }
        on_message(std::span<const std::byte>(carry_).subspan(length.size, held_ - length.size));
        ++messages_;
        held_ = 0;
    }
    // Counted in a register, since the callback's byte reads could otherwise alias messages_
    std::uint64_t delivered = 0;
    while (chunk.size() >= length.size) {
        const std::size_t bytes = read(chunk, length);
        if (bytes == 0) {
            failed_ = true;
            messages_ += delivered;
            return;
        }
        if (chunk.size() < length.size + bytes) {
            break;
        }
        on_message(chunk.subspan(length.size, bytes));
        ++delivered;
        chunk = chunk.subspan(length.size + bytes);
    }
    messages_ += delivered;
    hold(chunk);
}

}  // namespace darkstar::messages
