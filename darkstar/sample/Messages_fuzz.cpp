// Any bytes: a ping or a record decodes exactly when the size is right, and encodes back to the
// same bytes.
#include "darkstar/sample/Messages.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    using namespace darkstar::sample;
    const std::span<const std::byte> bytes(reinterpret_cast<const std::byte*>(data), size);
    const auto ping = decode_ping(bytes);
    if (ping.has_value() != (size == ping_bytes) || (ping && !std::ranges::equal(encode_ping(*ping), bytes))) {
        __builtin_trap();
    }
    const auto record = decode_record(bytes);
    if (record.has_value() != (size == record_bytes) || (record && !std::ranges::equal(encode_record(*record), bytes))) {
        __builtin_trap();
    }
    return 0;
}
