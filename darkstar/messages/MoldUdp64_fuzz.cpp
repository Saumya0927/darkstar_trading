// The packet reader agrees with a plain walk, and whole packets and requests give back their bytes
#include "darkstar/messages/MoldUdp64.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace {

using namespace darkstar::messages;

using Bytes = std::span<const std::byte>;
using Numbered = std::vector<std::pair<std::uint64_t, Bytes>>;

std::uint64_t number(Bytes bytes) {
    std::uint64_t value = 0;
    for (const std::byte byte : bytes) {
        value = (value << 8) | std::to_integer<std::uint64_t>(byte);
    }
    return value;
}

struct Plain {
    Numbered messages;
    bool whole = false;
};

// Nothing when the header alone rules the packet out
std::optional<Plain> walk(Bytes packet) {
    if (packet.size() < 20) {
        return std::nullopt;
    }
    const std::uint64_t first = number(packet.subspan(10, 8));
    const std::uint64_t count = number(packet.subspan(18, 2));
    const bool empty = count == 0 || count == 0xFFFF;
    if (empty && packet.size() != 20) {
        return std::nullopt;
    }
    Plain out;
    std::size_t at = 20;
    for (std::uint64_t i = 0; i < (empty ? 0 : count); ++i) {
        if (at + 2 > packet.size() || at + 2 + number(packet.subspan(at, 2)) > packet.size()) {
            return out;
        }
        const std::size_t length = number(packet.subspan(at, 2));
        out.messages.emplace_back(first + i, packet.subspan(at + 2, length));
        at += 2 + length;
    }
    out.whole = at == packet.size();
    return out;
}

bool same(const Numbered& a, const Numbered& b) {
    return std::ranges::equal(a, b, [](const auto& x, const auto& y) {
        return x.first == y.first && x.second.data() == y.second.data() &&
               x.second.size() == y.second.size();
    });
}

// Packing the messages again in a buffer of the packet's size must give the packet
bool packs_back(const mold::DownstreamHeader& header, const Numbered& messages, Bytes packet) {
    std::vector<std::byte> buffer(std::max<std::size_t>(packet.size(), 22), std::byte{0xFF});
    if (header.count == mold::end_of_session) {
        encode(header, std::span(buffer).first<mold::header_bytes>());
        return std::ranges::equal(std::span(buffer).first(mold::header_bytes), packet);
    }
    mold::Packer packer(buffer, header.session, header.sequence);
    const bool all_fit = std::ranges::all_of(
        messages, [&packer](const auto& message) { return packer.add(message.second); });
    return all_fit && std::ranges::equal(packer.finish(), packet);
}

bool request_agrees(Bytes input) {
    const auto request = mold::decode_request(input);
    if (!request) {
        return input.size() != mold::header_bytes;
    }
    std::array<std::byte, mold::header_bytes> again;
    again.fill(std::byte{0xFF});
    encode(*request, again);
    return std::ranges::equal(again, input);
}

bool packet_agrees(Bytes input) {
    const std::optional<Plain> plain = walk(input);
    const auto packet = mold::DownstreamPacket::read(input);
    if (!packet || !plain) {
        return packet.has_value() == plain.has_value();
    }
    Numbered messages;
    const mold::Walk stopped =
        packet->for_each_message([&messages](std::uint64_t sequence, Bytes message) {
            messages.emplace_back(sequence, message);
        });
    return same(messages, plain->messages) && stopped.whole == plain->whole &&
           stopped.next_sequence == packet->header().sequence + messages.size() &&
           (!stopped.whole || (packet->message_count() == messages.size() &&
                               packs_back(packet->header(), messages, input)));
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    const Bytes input(reinterpret_cast<const std::byte*>(data), size);
    if (!packet_agrees(input) || !request_agrees(input)) {
        __builtin_trap();
    }
    return 0;
}
