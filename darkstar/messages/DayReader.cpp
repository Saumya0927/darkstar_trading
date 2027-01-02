#include "darkstar/messages/DayReader.h"

#include "darkstar/platform/Assert.h"

#include <algorithm>

namespace darkstar::messages {

std::span<const std::byte> DayReader::complete_held(std::span<const std::byte> chunk) noexcept {
    if (held_ < length.size) {
        const std::size_t take = std::min(length.size - held_, chunk.size());
        copy_bytes(std::span(carry_).subspan(held_), chunk.first(take));
        held_ += take;
        chunk = chunk.subspan(take);
        if (held_ < length.size) {
            return chunk;
        }
    }
    const std::size_t bytes = read(carry_, length);
    if (bytes == 0) {
        failed_ = true;
        held_ = 0;
        return {};
    }
    const std::size_t take = std::min(length.size + bytes - held_, chunk.size());
    copy_bytes(std::span(carry_).subspan(held_), chunk.first(take));
    held_ += take;
    return chunk.subspan(take);
}

void DayReader::give(std::span<const std::byte> chunk) noexcept {
    DARKSTAR_ASSERT(chunk_.empty());
    chunk_ = failed_ ? std::span<const std::byte>{} : chunk;
}

bool DayReader::held_is_whole() const noexcept {
    return held_ >= length.size && held_ == length.size + read(carry_, length);
}

void DayReader::hold(std::span<const std::byte> rest) noexcept {
    DARKSTAR_ASSERT(rest.size() < carry_.size());
    copy_bytes(carry_, rest);
    held_ = rest.size();
}

}  // namespace darkstar::messages
