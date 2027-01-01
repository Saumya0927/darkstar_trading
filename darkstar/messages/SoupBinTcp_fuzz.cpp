// However a stream is cut into reads, the reassembler agrees with a plain walk of it, and every
// packet it gives encodes back to its bytes
#include "darkstar/messages/OrderSession.h"
#include "darkstar/messages/Reassembler.h"
#include "darkstar/messages/SoupBinTcp.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace {

using namespace darkstar::messages;

using Bytes = std::span<const std::byte>;

struct Plain {
    std::vector<Bytes> packets;  // each with its length and type
    bool failed = false;
};

Plain walk(Bytes stream) {
    Plain out;
    while (stream.size() >= 2) {
        const std::size_t length = (std::to_integer<std::size_t>(stream[0]) << 8) |
                                   std::to_integer<std::size_t>(stream[1]);
        out.failed = length == 0 || length > 1'024;
        if (out.failed || stream.size() < 2 + length) {
            break;
        }
        out.packets.push_back(stream.first(2 + length));
        stream = stream.subspan(2 + length);
    }
    return out;
}

// What the specification says a payload of this type may hold
bool right_size(char type, std::size_t payload) {
    switch (type) {
    case '+':
    case 'S':
    case 'U':
        return true;
    case 'L':
        return payload == 46;
    case 'A':
        return payload == 30;
    case 'J':
        return payload == 1;
    case 'H':
    case 'Z':
    case 'R':
    case 'O':
        return payload == 0;
    default:
        return false;
    }
}

// Spaces, then a number below 2^64 without extra zeros in front, the only form encoders write
bool canonical(Bytes text) {
    const std::string_view all(reinterpret_cast<const char*>(text.data()), text.size());
    const std::size_t start = all.find_first_not_of(' ');
    if (start == std::string_view::npos || all[start] < '0' || all[start] > '9') {
        return false;
    }
    return all.size() - start == 1 || all[start] != '0';
}

// What the text says, or nothing unless it is spaces and then digits below 2^64
std::optional<std::uint64_t> number(Bytes text) {
    constexpr std::uint64_t most = std::numeric_limits<std::uint64_t>::max();
    std::optional<std::uint64_t> value;
    for (const std::byte byte : text) {
        if (byte == std::byte{' '} && !value) {
            continue;
        }
        const std::uint64_t digit = std::to_integer<std::uint64_t>(byte) - '0';
        if (digit > 9 || value.value_or(0) > (most - digit) / 10) {
            return std::nullopt;
        }
        value = value.value_or(0) * 10 + digit;
    }
    return value;
}

// A session name parses exactly when it is ten digits, and then gives the same name back
bool session_agrees(const SessionName& name) {
    const auto session = parse_session_name(name);
    const bool digits =
        std::ranges::all_of(name,
                            [](char c) { return std::string_view("0123456789").contains(c); });
    return session.has_value() == digits && (!session || session_name(*session) == name);
}

// Only the canonical form of a sequence number comes back, since others mean the same number
template <class Login, class Decode>
bool login_encodes_back(const soup::SoupPacket& packet, Bytes bytes, Decode decode) {
    const auto login = decode(packet);
    const bool fits = packet.type == Login::type && bytes.size() == Login::packet_bytes;
    const auto expected = fits ? number(bytes.last(20)) : std::nullopt;
    if (!login || !expected) {
        return login.has_value() == expected.has_value();
    }
    std::array<std::byte, Login::packet_bytes> again;
    again.fill(std::byte{0xFF});
    encode(*login, again);
    const std::size_t text = Login::packet_bytes - 20;
    const Bytes payload = Bytes(again).subspan(soup::header_bytes);
    return soup::well_formed(packet) && login->next_sequence == *expected &&
           session_agrees(login->session) &&
           decode(soup::SoupPacket{.type = packet.type, .payload = payload}) == login &&
           std::ranges::equal(Bytes(again).first(text), bytes.first(text)) &&
           (!canonical(bytes.subspan(text)) || std::ranges::equal(again, bytes));
}

bool encodes_back(const soup::SoupPacket& packet, Bytes bytes) {
    if (soup::well_formed(packet) !=
        right_size(static_cast<char>(packet.type), packet.payload.size())) {
        return false;
    }
    if (soup::well_formed(packet)) {
        std::array<std::byte, 1'026> again;
        again.fill(std::byte{0xFF});
        const std::size_t size = soup::encode(packet, again);
        if (!std::ranges::equal(Bytes(again).first(size), bytes)) {
            return false;
        }
    }
    const auto rejected = soup::decode_login_rejected(packet);
    return rejected.has_value() == (bytes[2] == std::byte{'J'} && bytes.size() == 4) &&
           (!rejected || static_cast<char>(rejected->reason) == static_cast<char>(bytes[3])) &&
           login_encodes_back<soup::LoginRequest>(packet, bytes, soup::decode_login_request) &&
           login_encodes_back<soup::LoginAccepted>(packet, bytes, soup::decode_login_accepted);
}

// Feeds the stream in reads of the sizes next_read gives and checks each packet as it comes out
template <class NextRead>
bool agrees(Bytes stream, const Plain& plain, NextRead next_read) {
    const auto reassembler = std::make_unique<soup::Reassembler>();
    std::size_t seen = 0;
    while (!stream.empty() && !reassembler->failed()) {
        const std::span<std::byte> space = reassembler->space();
        const std::size_t size = std::min({next_read(), space.size(), stream.size()});
        std::ranges::copy(stream.first(size), space.begin());
        reassembler->received(size);
        stream = stream.subspan(size);
        while (const auto packet = reassembler->next()) {
            if (seen == plain.packets.size() ||
                static_cast<char>(packet->type) != static_cast<char>(plain.packets[seen][2]) ||
                !std::ranges::equal(packet->payload, plain.packets[seen].subspan(3)) ||
                !encodes_back(*packet, plain.packets[seen])) {
                return false;
            }
            ++seen;
        }
    }
    return seen == plain.packets.size() && reassembler->failed() == plain.failed;
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    const Bytes stream(reinterpret_cast<const std::byte*>(data), size);
    const Plain plain = walk(stream);
    std::size_t step = 0;
    const auto drawn = [&] { return 1 + std::to_integer<std::size_t>(stream[step++ % size]); };
    if (!agrees(stream, plain, [] { return std::size_t{5}; }) ||
        !agrees(stream, plain, [] { return soup::reassembler_bytes; }) ||
        !agrees(stream, plain, drawn)) {
        __builtin_trap();
    }
    return 0;
}
