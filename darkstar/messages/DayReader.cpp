#include "darkstar/messages/DayReader.h"

#include "darkstar/platform/Assert.h"

#include <algorithm>
#include <cstring>

namespace darkstar::messages {

namespace {

// memcpy needs real pointers even for no bytes, and an empty span's may be null
void copy(std::byte* to, std::span<const std::byte> from) noexcept {
    if (!from.empty()) {
        std::memcpy(to, from.data(), from.size());
    }
}

}  // namespace

std::span<const std::byte> DayReader::complete_held(std::span<const std::byte> chunk) noexcept {
    if (held_ < length.size) {
        const std::size_t take = std::min(length.size - held_, chunk.size());
        copy(carry_.data() + held_, chunk.first(take));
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
    copy(carry_.data() + held_, chunk.first(take));
    held_ += take;
    return chunk.subspan(take);
}

bool DayReader::held_is_whole() const noexcept {
    return held_ >= length.size && held_ == length.size + read(carry_, length);
}

void DayReader::hold(std::span<const std::byte> rest) noexcept {
    DARKSTAR_ASSERT(rest.size() < carry_.size());
    copy(carry_.data(), rest);
    held_ = rest.size();
}

}  // namespace darkstar::messages
