#pragma once

#include <cstddef>

namespace darkstar::platform {

// Intel's L2 prefetcher fetches cache lines in aligned 128 byte pairs so data two threads write
// needs 128 bytes between it. std::hardware_destructive_interference_size is only 64
inline constexpr std::size_t no_false_sharing = 128;

}  // namespace darkstar::platform
