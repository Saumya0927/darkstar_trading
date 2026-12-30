// Every message of the excerpt, read through the day reader and dispatch, rendered one a line
#include "darkstar/messages/DayReader.h"
#include "darkstar/messages/Itch.h"
#include "darkstar/messages/Text.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>
#include <span>
#include <string>

namespace {

struct Lines {
    std::string text;
    template <class Message>
    void on(const Message& message) {
        std::array<char, darkstar::messages::itch::longest_line> line{};
        text.append(line.data(), render(message, line));
        text += '\n';
    }
};

// Seven bytes is shorter than any message so every message reaches the handler through the carry
constexpr std::size_t chunk = 7;

}  // namespace

std::string golden_render(std::span<const std::byte> input) {
    using namespace darkstar::messages;
    const auto reader = std::make_unique<DayReader>();
    Lines lines;
    const auto deliver = [&lines](std::span<const std::byte> message) {
        if (itch::dispatch_itch(message, lines) != Dispatch::handled) {
            lines.text += "not handled\n";
        }
    };
    for (std::size_t at = 0; at < input.size(); at += chunk) {
        reader->feed(input.subspan(at, std::min(chunk, input.size() - at)), deliver);
    }
    if (reader->failed() || reader->pending() != 0) {
        lines.text += "the input does not end on a whole message\n";
    }
    return lines.text;
}
