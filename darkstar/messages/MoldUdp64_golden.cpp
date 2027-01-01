// Every packet's header line, then each message's line after its sequence number
#include "darkstar/messages/DayReader.h"
#include "darkstar/messages/Itch.h"
#include "darkstar/messages/MoldUdp64.h"
#include "darkstar/messages/Text.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>

namespace {

using namespace darkstar::messages;

struct Lines {
    std::string text;
    template <class Message>
    void on(const Message& message) {
        std::array<char, longest_line> line{};
        text.append(line.data(), render(message, line));
        text += '\n';
    }
};

// Packing the same messages again must give the packet's own bytes
bool rebuilds(const mold::DownstreamPacket& packet, std::span<const std::byte> bytes) {
    std::array<std::byte, 1'400> buffer;
    buffer.fill(std::byte{0xFF});
    const mold::DownstreamHeader& header = packet.header();
    if (packet.message_count() == 0) {
        std::array<std::byte, mold::header_bytes> alone;
        alone.fill(std::byte{0xFF});
        encode(header, alone);
        return std::ranges::equal(alone, bytes);
    }
    mold::Packer packer(buffer, header.session, header.sequence);
    bool added = true;
    (void)packet.for_each_message([&](std::uint64_t, std::span<const std::byte> message) {
        added = added && packer.add(message);
    });
    return added && std::ranges::equal(packer.finish(), bytes);
}

void render_packet(std::span<const std::byte> bytes, Lines& lines) {
    const auto packet = mold::DownstreamPacket::read(bytes);
    if (!packet) {
        lines.text += "not a packet\n";
        return;
    }
    lines.on(packet->header());
    const mold::Walk walk =
        packet->for_each_message([&](std::uint64_t sequence, std::span<const std::byte> message) {
            lines.text += "sequence=" + std::to_string(sequence) + ' ';
            if (itch::dispatch_itch(message, lines) != Dispatch::handled) {
                lines.text += "not handled\n";
            }
        });
    if (!walk.whole) {
        lines.text += "malformed\n";
    }
    if (!rebuilds(*packet, bytes)) {
        lines.text += "the packer rebuilds it differently\n";
    }
}

// Seven bytes is shorter than any packet so every packet reaches the handler through the carry
constexpr std::size_t chunk = 7;

}  // namespace

std::string golden_render(std::span<const std::byte> input) {
    const auto reader = std::make_unique<DayReader>();
    Lines lines;
    const auto deliver = [&lines](std::span<const std::byte> packet) { render_packet(packet,
                                                                                     lines); };
    for (std::size_t at = 0; at < input.size(); at += chunk) {
        reader->feed(input.subspan(at, std::min(chunk, input.size() - at)), deliver);
    }
    if (reader->failed() || reader->pending() != 0) {
        lines.text += "the input does not end on a whole packet\n";
    }
    return lines.text;
}
