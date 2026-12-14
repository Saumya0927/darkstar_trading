#include "darkstar/testkit/Seed.h"

#include <gtest/gtest.h>

#include <optional>
#include <string>

namespace darkstar::testkit {

namespace {
std::optional<std::uint64_t> forced;
}  // namespace

std::uint64_t fnv1a64(std::string_view text) noexcept {
    std::uint64_t hash = 0xcbf29ce484222325ULL;
    for (const char c : text) {
        hash ^= static_cast<unsigned char>(c);
        hash *= 0x100000001b3ULL;
    }
    return hash;
}

std::uint64_t seed() {
    if (forced) {
        return *forced;
    }
    const testing::TestInfo* info = testing::UnitTest::GetInstance()->current_test_info();
    if (info == nullptr) {
        return fnv1a64("");
    }
    return fnv1a64(std::string(info->test_suite_name()) + "." + info->name());
}

void force_seed(std::uint64_t value) { forced = value; }

}  // namespace darkstar::testkit
