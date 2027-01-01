// In each direction dispatch must handle an input exactly when its type, size and options are
// right, and every message it decodes must encode back to its bytes, options aside
#include "darkstar/messages/Ouch.h"
#include "darkstar/messages/Text.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace {

using namespace darkstar::messages;

using Bytes = std::span<const std::byte>;

enum class Appendage : std::uint8_t { none, always, optional };

// A message's size up to where an appendage length goes, from the specification's tables
struct Kind {
    std::size_t fixed;
    char type;
    Appendage appendage;
};

constexpr std::array from_client{
    Kind{45, 'O', Appendage::always},
    Kind{38, 'U', Appendage::always},
    Kind{9, 'X', Appendage::optional},
    Kind{1, 'Q', Appendage::optional},
};

constexpr std::array from_venue{
    Kind{10, 'S', Appendage::none},     Kind{62, 'A', Appendage::always},
    Kind{66, 'U', Appendage::always},   Kind{18, 'C', Appendage::optional},
    Kind{34, 'E', Appendage::always},   Kind{29, 'J', Appendage::optional},
    Kind{13, 'I', Appendage::optional}, Kind{13, 'Q', Appendage::optional},
};

// The tags of the options after a message's fixed part, or nothing when they are malformed
std::optional<std::vector<std::uint8_t>> tags_in(Bytes rest) {
    if (rest.size() < 2 || ((std::to_integer<std::size_t>(rest[0]) << 8) |
                            std::to_integer<std::size_t>(rest[1])) != rest.size() - 2) {
        return std::nullopt;
    }
    std::vector<std::uint8_t> tags;
    for (std::size_t at = 2; at < rest.size();) {
        const auto length = std::to_integer<std::size_t>(rest[at]);
        if (length == 0 || at + 1 + length > rest.size()) {
            return std::nullopt;
        }
        tags.push_back(std::to_integer<std::uint8_t>(rest[at + 1]));
        at += 1 + length;
    }
    return tags;
}

struct Expected {
    Dispatch result = Dispatch::bad_size;
    std::vector<std::uint8_t> tags;
    std::size_t fixed = 0;
};

Expected expect(Bytes input, std::span<const Kind> kinds) {
    if (input.empty()) {
        return {};
    }
    const auto kind = std::ranges::find(kinds, static_cast<char>(input[0]), &Kind::type);
    if (kind == kinds.end()) {
        return {.result = Dispatch::unknown_type, .tags = {}, .fixed = 0};
    }
    const bool bare = input.size() == kind->fixed && kind->appendage != Appendage::always;
    if (bare) {
        return {.result = Dispatch::handled, .tags = {}, .fixed = kind->fixed};
    }
    if (input.size() < kind->fixed || kind->appendage == Appendage::none) {
        return {};
    }
    const auto tags = tags_in(input.subspan(kind->fixed));
    return tags ? Expected{.result = Dispatch::handled, .tags = *tags, .fixed = kind->fixed}
                : Expected{};
}

struct Checks {
    Bytes input;
    const std::vector<std::uint8_t>& tags;
    std::size_t fixed;
    bool agrees = true;

    template <class Message>
    void on(const Message& message) {
        if constexpr (requires { message.options; }) {
            const std::size_t kept = std::min(tags.size(), message.options.tags.size());
            agrees = message.options.count == tags.size() &&
                     std::ranges::equal(std::span(message.options.tags).first(kept),
                                        std::span(tags).first(kept));
        }
        std::array<char, longest_line> line{};
        const std::size_t length = render(message, line);
        agrees = agrees && length != 0 &&
                 std::ranges::all_of(std::span(line).first(length),
                                     [](char c) { return c >= ' ' && c <= '~'; });
        // Without its options the message must encode to its bytes, up to where they began
        Message bare = message;
        if constexpr (requires { bare.options; }) {
            bare.options = {};
        }
        std::array<std::byte, Message::bytes> again;
        again.fill(std::byte{0xFF});
        encode(bare, again);
        const std::size_t own = input.size() == Message::bytes ? Message::bytes : fixed;
        agrees = agrees && std::ranges::equal(Bytes(again).first(own), input.first(own));
    }
};

template <class Dispatcher>
bool agrees(Bytes input, std::span<const Kind> kinds, Dispatcher dispatch) {
    const Expected expected = expect(input, kinds);
    Checks checks{.input = input, .tags = expected.tags, .fixed = expected.fixed};
    return dispatch(input, checks) == expected.result && checks.agrees;
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    const Bytes input(reinterpret_cast<const std::byte*>(data), size);
    const auto client = [](Bytes m, Checks& c) { return ouch::dispatch_from_client(m, c); };
    const auto venue = [](Bytes m, Checks& c) { return ouch::dispatch_from_venue(m, c); };
    if (!agrees(input, from_client, client) || !agrees(input, from_venue, venue)) {
        __builtin_trap();
    }
    return 0;
}
