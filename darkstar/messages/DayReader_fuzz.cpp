// Fed whole or in 7 byte chunks, or asked for each message of chunks the input sizes, the reader
// agrees with a plain walk
#include "darkstar/messages/DayReader.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace {

struct Seen {
    std::vector<std::byte> bytes;
    std::uint64_t count = 0;
    void operator()(std::span<const std::byte> message) {
        bytes.push_back(std::byte{static_cast<unsigned char>(message.size() >> 8)});
        bytes.push_back(std::byte{static_cast<unsigned char>(message.size() & 0xFF)});
        bytes.insert(bytes.end(), message.begin(), message.end());
        ++count;
    }
};

struct Plain {
    Seen seen;
    bool failed = false;
    std::size_t pending = 0;
};

Plain walk(std::span<const std::byte> input) {
    Plain out;
    while (input.size() >= 2) {
        const std::size_t length =
            (std::to_integer<std::size_t>(input[0]) << 8) | std::to_integer<std::size_t>(input[1]);
        if (length == 0) {
            out.failed = true;
            return out;
        }
        if (input.size() < 2 + length) {
            break;
        }
        out.seen(input.subspan(2, length));
        input = input.subspan(2 + length);
    }
    out.pending = input.size();
    return out;
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    using darkstar::messages::DayReader;
    const std::span<const std::byte> input(reinterpret_cast<const std::byte*>(data), size);
    const Plain plain = walk(input);
    const auto whole = std::make_unique<DayReader>();
    Seen whole_seen;
    whole->feed(input, whole_seen);
    const auto chunked = std::make_unique<DayReader>();
    Seen chunked_seen;
    for (std::size_t at = 0; at < size; at += 7) {
        chunked->feed(input.subspan(at, std::min<std::size_t>(7, size - at)), chunked_seen);
    }
    // Chunk sizes from 0 to 7 drawn from the input itself, an empty chunk followed by one byte.
    // Asked once more after nothing, the reader must still have nothing
    const auto varied = std::make_unique<DayReader>();
    Seen varied_seen;
    const auto ask = [&](std::span<const std::byte> chunk) {
        varied->give(chunk);
        while (const auto message = varied->next()) {
            varied_seen(*message);
        }
        if (varied->next().has_value()) {
            __builtin_trap();
        }
    };
    for (std::size_t at = 0, step = 0; at < size; ++step) {
        std::size_t n = std::to_integer<std::size_t>(input[step % size]) % 8;
        if (n == 0) {
            ask({});
            n = 1;
        }
        n = std::min(n, size - at);
        ask(input.subspan(at, n));
        at += n;
    }
    for (const auto* reader : {whole.get(), chunked.get(), varied.get()}) {
        if (reader->failed() != plain.failed || reader->messages() != plain.seen.count ||
            reader->pending() != plain.pending) {
            __builtin_trap();
        }
    }
    if (whole_seen.bytes != plain.seen.bytes || chunked_seen.bytes != plain.seen.bytes ||
        varied_seen.bytes != plain.seen.bytes) {
        __builtin_trap();
    }
    return 0;
}
