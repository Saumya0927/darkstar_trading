#pragma once

#include "darkstar/messages/Fields.h"

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <type_traits>
#include <utility>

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

    // For a caller that stops between messages. The chunk stays in use until next returns nothing
    void give(std::span<const std::byte> chunk) noexcept;
    // The next whole message, as a span valid until the call after
    [[nodiscard]] std::optional<std::span<const std::byte>> next() noexcept;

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

    std::span<const std::byte> chunk_;  // what next has not reached yet
    std::size_t held_ = 0;
    std::uint64_t messages_ = 0;
    bool failed_ = false;
    // The longest message and its length, the most a chunk's edge can cut
    std::array<std::byte, length.size + 65'535> carry_{};
};

// Inline, since the replayer asks once for each of the day's messages
inline std::optional<std::span<const std::byte>> DayReader::next() noexcept {
    if (held_ != 0) {
        chunk_ = complete_held(chunk_);
        if (!held_is_whole()) {
            return std::nullopt;
        }
        ++messages_;
        // The carry keeps the message's bytes until a later call holds the next one
        return std::span<const std::byte>(carry_).subspan(length.size,
                                                          std::exchange(held_, 0) - length.size);
    }
    if (chunk_.size() >= length.size) {
        const std::size_t bytes = read(chunk_, length);
        if (bytes == 0) {
            failed_ = true;
            chunk_ = {};
            return std::nullopt;
        }
        if (chunk_.size() >= length.size + bytes) {
            const std::span<const std::byte> message = chunk_.subspan(length.size, bytes);
            chunk_ = chunk_.subspan(length.size + bytes);
            ++messages_;
            return message;
        }
    }
    hold(std::exchange(chunk_, {}));
    return std::nullopt;
}

template <class F>
    requires std::invocable<F&, std::span<const std::byte>>
void DayReader::feed(std::span<const std::byte> chunk, F&& on_message) noexcept(
    std::is_nothrow_invocable_v<F&, std::span<const std::byte>>) {
    give(chunk);
    while (const auto message = next()) {
        on_message(*message);
    }
}

}  // namespace darkstar::messages
