#pragma once

#include <cstdint>
#include <string_view>

namespace darkstar::testkit {

std::uint64_t fnv1a64(std::string_view text) noexcept;

// The seed of the running test: --seed=N if given, else FNV-1a 64 of its Suite.Test name.
std::uint64_t seed();
void force_seed(std::uint64_t seed);

}  // namespace darkstar::testkit
