// Every packet of the stream on one line, a payload without its own struct in hex
#include "darkstar/messages/Reassembler.h"
#include "darkstar/messages/SoupBinTcp.h"
#include "darkstar/messages/Text.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>

namespace {

using namespace darkstar::messages;

template <class T>
std::string line_of(const T& value) {
    std::array<char, longest_line> line{};
    return std::string(line.data(), render(value, line));
}

std::string hex(std::span<const std::byte> bytes) {
    constexpr std::string_view digits = "0123456789ABCDEF";
    std::string out;
    for (const std::byte byte : bytes) {
        const auto value = std::to_integer<unsigned>(byte);
        out += digits[value >> 4];
        out += digits[value & 0xF];
    }
    return out;
}

// Encoding what was decoded must give the stream's own bytes
template <class Login>
std::string login_line(const Login& login, std::span<const std::byte> bytes) {
    std::array<std::byte, Login::packet_bytes> again;
    again.fill(std::byte{0xFF});
    encode(login, again);
    return line_of(login) + (std::ranges::equal(again, bytes) ? "" : " encodes differently");
}

std::string packet_line(const soup::SoupPacket& packet, std::span<const std::byte> bytes) {
    if (!soup::well_formed(packet)) {
        return "not well formed";
    }
    if (const auto request = soup::decode_login_request(packet)) {
        return login_line(*request, bytes);
    }
    if (const auto accepted = soup::decode_login_accepted(packet)) {
        return login_line(*accepted, bytes);
    }
    if (const auto rejected = soup::decode_login_rejected(packet)) {
        return login_line(*rejected, bytes);
    }
    std::array<std::byte, soup::header_bytes + soup::max_payload> again;
    again.fill(std::byte{0xFF});
    const std::size_t size = soup::encode(packet, again);
    std::string line = line_of(packet);
    if (!packet.payload.empty()) {
        line += " payload=" + hex(packet.payload);
    }
    const bool same = std::ranges::equal(std::span(again).first(size), bytes);
    return line + (same ? "" : " encodes differently");
}

// Seven bytes is shorter than all but the empty packets, which makes most arrive in pieces
constexpr std::size_t read_size = 7;

}  // namespace

std::string golden_render(std::span<const std::byte> input) {
    soup::Reassembler reassembler;
    std::string text;
    std::size_t packet_start = 0;
    for (std::size_t at = 0; at < input.size(); at += read_size) {
        const auto read = input.subspan(at, std::min(read_size, input.size() - at));
        std::ranges::copy(read, reassembler.space().begin());
        reassembler.received(read.size());
        while (const auto packet = reassembler.next()) {
            const std::size_t size = soup::header_bytes + packet->payload.size();
            text += packet_line(*packet, input.subspan(packet_start, size)) + '\n';
            packet_start += size;
        }
    }
    if (reassembler.failed() || packet_start != input.size()) {
        text += "the input does not end on a whole packet\n";
    }
    return text;
}
