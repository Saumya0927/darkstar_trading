// Any bytes, read as a replayed choice sequence, must give values inside every generator's range.
#include "darkstar/testkit/Generators.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <tuple>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    using namespace darkstar::testkit;
    std::vector<std::uint64_t> choices(size / 8);
    if (!choices.empty()) {
        std::memcpy(choices.data(), data, choices.size() * 8);
    }
    Source source(choices);
    const auto gen = vectors(tuples(integers(-5, 5), bytes(16)), 32);
    const auto values = gen.generate(source);
    if (values.size() > 32) {
        __builtin_trap();
    }
    for (const auto& [number, raw] : values) {
        if (number < -5 || number > 5 || raw.size() > 16) {
            __builtin_trap();
        }
    }
    return 0;
}
