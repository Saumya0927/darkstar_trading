// Every message of the stream on one line, what the thread sends before what the venue answers
#include "darkstar/messages/Ouch.h"
#include "darkstar/messages/Reassembler.h"
#include "darkstar/messages/Text.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include <string>

namespace {

using namespace darkstar::messages;

// Renders a message and, when it carries no options, encodes it again to compare the bytes
struct Lines {
    std::string text;
    std::span<const std::byte> bytes;

    template <class Message>
    void on(const Message& message) {
        std::array<char, longest_line> line{};
        text.append(line.data(), render(message, line));
        if (!carries_options(message)) {
            std::array<std::byte, Message::bytes> again;
            again.fill(std::byte{0xFF});
            encode(message, again);
            text += std::ranges::equal(again, bytes) ? "" : " encodes differently";
        }
        text += '\n';
    }

    template <class Message>
    static bool carries_options(const Message& message) {
        if constexpr (requires { message.options; }) {
            return message.options.count != 0;
        } else {
            return false;
        }
    }
};

Dispatch dispatch(const soup::SoupPacket& packet, Lines& lines) {
    return packet.type == soup::SoupType::unsequenced
               ? ouch::dispatch_from_client(packet.payload, lines)
               : ouch::dispatch_from_venue(packet.payload, lines);
}

}  // namespace

std::string golden_render(std::span<const std::byte> input) {
    soup::Reassembler reassembler;
    Lines lines;
    while (!input.empty()) {
        const std::span<std::byte> space = reassembler.space();
        const std::size_t size = std::min(space.size(), input.size());
        std::ranges::copy(input.first(size), space.begin());
        reassembler.received(size);
        input = input.subspan(size);
        while (const auto packet = reassembler.next()) {
            lines.bytes = packet->payload;
            if (dispatch(*packet, lines) != Dispatch::handled) {
                lines.text += "not handled\n";
            }
        }
    }
    return lines.text;
}
