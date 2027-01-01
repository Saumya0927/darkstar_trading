#include "darkstar/messages/SoupBinTcp.h"
#include "darkstar/messages/Codec_test.h"
#include "darkstar/messages/Text.h"

#include "darkstar/testkit/Generators.h"
#include "darkstar/testkit/Property.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace darkstar::messages::soup {
namespace {

using namespace codec_test;

constexpr std::uint64_t largest = std::numeric_limits<std::uint64_t>::max();
constexpr SessionName epoch7_thread1{'0', '0', '0', '0', '0', '0', '0', '7', '0', '1'};

const LoginRequest login{
    .next_sequence = 42,
    .username = {'d', 'a', 'r', 'k', 's', 't'},
    .password = {'s', 'e', 'c', 'r', 'e', 't', ' ', ' ', ' ', ' '},
    .session = epoch7_thread1,
};

template <class Login>
std::array<std::byte, Login::packet_bytes> encoded(const Login& value) {
    std::array<std::byte, Login::packet_bytes> out;
    out.fill(std::byte{0xFF});
    encode(value, out);
    return out;
}

// One whole packet's type and payload, as the reassembler hands them over
SoupPacket packet_in(std::span<const std::byte> bytes) {
    EXPECT_EQ(read(bytes, layout::header::length), bytes.size() - layout::header::length.size);
    return {.type = read(bytes, layout::header::type), .payload = bytes.subspan(header_bytes)};
}

std::vector<std::byte> bytes_of(std::string_view text) {
    const auto bytes = std::as_bytes(std::span(text));
    return {bytes.begin(), bytes.end()};
}

std::vector<std::byte> encoded_packet(SoupType type, std::span<const std::byte> payload) {
    std::vector<std::byte> out(header_bytes + payload.size());
    EXPECT_EQ(encode(SoupPacket{.type = type, .payload = payload}, out), out.size());
    return out;
}

// What both login decoders make of the same 20 characters, or nothing when they disagree
std::optional<std::uint64_t> sequence_in(std::string_view text) {
    EXPECT_EQ(text.size(), 20U);
    auto request = encoded(login);
    std::ranges::copy(bytes_of(text), request.end() - 20);
    auto accepted = encoded(LoginAccepted{.next_sequence = 42, .session = epoch7_thread1});
    std::ranges::copy(bytes_of(text), accepted.end() - 20);
    const auto from_request = decode_login_request(packet_in(request)).transform([](const auto& v) {
        return v.next_sequence;
    });
    const auto from_accepted =
        decode_login_accepted(packet_in(accepted)).transform([](const auto& v) {
            return v.next_sequence;
        });
    EXPECT_EQ(from_request, from_accepted);
    return from_request;
}

TEST(SoupBinTcp, EveryDefinedCode) {
    EXPECT_EQ(defined_bytes<SoupType>(), "+AHJLORSUZ");
    EXPECT_EQ(defined_bytes<LoginRejectReason>(), "AS");
    static_assert(plain<LoginRequest, LoginAccepted, LoginRejected>);
}

TEST(SoupBinTcp, LoginRequestBytes) {
    std::vector<std::byte> expected = bytes_of(std::string_view("\x00\x2FL", 3));
    std::ranges::copy(bytes_of("darkstsecret    0000000701                  42"),
                      std::back_inserter(expected));
    ASSERT_EQ(expected.size(), LoginRequest::packet_bytes);
    const auto bytes = encoded(login);
    EXPECT_TRUE(std::ranges::equal(bytes, expected));
    EXPECT_EQ(decode_login_request(packet_in(bytes)), login);
}

TEST(SoupBinTcp, LoginAcceptedBytes) {
    const LoginAccepted accepted{.next_sequence = largest, .session = epoch7_thread1};
    std::vector<std::byte> expected = bytes_of(std::string_view("\x00\x1F\x41", 3));
    std::ranges::copy(bytes_of("000000070118446744073709551615"), std::back_inserter(expected));
    ASSERT_EQ(expected.size(), LoginAccepted::packet_bytes);
    const auto bytes = encoded(accepted);
    EXPECT_TRUE(std::ranges::equal(bytes, expected));
    EXPECT_EQ(decode_login_accepted(packet_in(bytes)), accepted);
}

// Zero asks for the newest message and must be written as a digit
TEST(SoupBinTcp, SequenceNumberZeroIsWritten) {
    const auto bytes = encoded(LoginAccepted{.next_sequence = 0, .session = epoch7_thread1});
    EXPECT_TRUE(std::ranges::equal(std::span(bytes).last(20), bytes_of("                   0")));
}

TEST(SoupBinTcp, LoginRejectedBytes) {
    const LoginRejected rejected{.reason = LoginRejectReason::session_not_available};
    const auto bytes = encoded(rejected);
    EXPECT_EQ(bytes, from<4>({0x00, 0x02, 0x4A, 0x53}));
    EXPECT_EQ(decode_login_rejected(packet_in(bytes)), rejected);
}

TEST(SoupBinTcp, SequenceNumberText) {
    EXPECT_EQ(sequence_in("                  42"), 42U);
    EXPECT_EQ(sequence_in("                   0"), 0U);
    EXPECT_EQ(sequence_in("00000000000000000042"), 42U);
    EXPECT_EQ(sequence_in("18446744073709551615"), largest);
    for (const std::string_view text : {
             "                    ", "18446744073709551616", "99999999999999999999",
             "                  +5", "                  -1", "                 4 2",
             "42                  ", "                4.2 ", "                0x2A",
             "\t                 42"}) {
        EXPECT_EQ(sequence_in(text), std::nullopt) << '"' << text << '"';
    }
    constexpr std::string_view nul_at_the_end("                  4\0", 20);
    EXPECT_EQ(sequence_in(nul_at_the_end), std::nullopt);
}

TEST(SoupBinTcp, PacketsEncodeExactly) {
    EXPECT_EQ(encoded_packet(SoupType::client_heartbeat, {}), bytes_of({"\x00\x01R", 3}));
    EXPECT_EQ(encoded_packet(SoupType::server_heartbeat, {}), bytes_of({"\x00\x01H", 3}));
    EXPECT_EQ(encoded_packet(SoupType::end_of_session, {}), bytes_of({"\x00\x01Z", 3}));
    EXPECT_EQ(encoded_packet(SoupType::logout_request, {}), bytes_of({"\x00\x01O", 3}));
    const auto payload = bytes_of("order");
    EXPECT_EQ(encoded_packet(SoupType::debug, payload), bytes_of({"\x00\x06+order", 8}));
    EXPECT_EQ(encoded_packet(SoupType::sequenced, payload), bytes_of({"\x00\x06Sorder", 8}));
    EXPECT_EQ(encoded_packet(SoupType::unsequenced, payload), bytes_of({"\x00\x06Uorder", 8}));
}

TEST(SoupBinTcp, EncodeStopsAtThePacketsEnd) {
    std::array<std::byte, 12> out{};
    out.fill(std::byte{0xA5});
    const auto payload = bytes_of("order");
    EXPECT_EQ(encode(SoupPacket{.type = SoupType::unsequenced, .payload = payload}, out), 8U);
    EXPECT_TRUE(std::ranges::all_of(std::span(out).subspan(8),
                                    [](std::byte b) { return b == std::byte{0xA5}; }));
}

TEST(SoupBinTcp, StartPacketLeavesRoomForThePayload) {
    std::array<std::byte, 8> out{};
    const std::span<std::byte, 5> payload = start_packet(SoupType::unsequenced, std::span(out));
    std::ranges::copy(bytes_of("order"), payload.begin());
    EXPECT_TRUE(std::ranges::equal(out, encoded_packet(SoupType::unsequenced, bytes_of("order"))));
}

// A send buffer fills up in ordinary use, and a packet that does not fit is refused whole
TEST(SoupBinTcp, EncodeRefusesWhatDoesNotFit) {
    std::array<std::byte, 8> out{};
    const auto payload = bytes_of("order");
    const SoupPacket packet{.type = SoupType::unsequenced, .payload = payload};
    EXPECT_EQ(encode(packet, std::span(out).first(7)), 0U);
    EXPECT_EQ(out, (std::array<std::byte, 8>{}));
    EXPECT_EQ(encode(packet, {}), 0U);
    EXPECT_EQ(encode(packet, out), 8U);
}

TEST(SoupBinTcp, LongestPayload) {
    const std::vector<std::byte> payload(max_payload, std::byte{7});
    const auto bytes = encoded_packet(SoupType::sequenced, payload);
    EXPECT_EQ(bytes.size(), 1'026U);
    EXPECT_EQ(read(bytes, layout::header::length), max_packet_length);
#ifdef DARKSTAR_ASSERTIONS
    const std::vector<std::byte> too_long(max_payload + 1);
    std::vector<std::byte> out(2'000);
    EXPECT_DEATH(static_cast<void>(
                     encode(SoupPacket{.type = SoupType::sequenced, .payload = too_long}, out)),
                 "assertion failed: well_formed");
#endif
}

// Every type byte against every payload size up to one past the longest packet with a fixed size
TEST(SoupBinTcp, WellFormedNeedsADefinedTypeAndItsSize) {
    const std::array<std::byte, LoginRequest::packet_bytes> payload{};
    for (unsigned value = 0; value < 256; ++value) {
        const std::array<std::byte, 1> byte{std::byte{static_cast<unsigned char>(value)}};
        const SoupType type = read(byte, Code<SoupType, 0>{});
        const auto c = static_cast<char>(value);
        for (std::size_t size = 0; size <= payload.size(); ++size) {
            const bool any_size = c == '+' || c == 'S' || c == 'U';
            const bool empty = (c == 'H' || c == 'Z' || c == 'R' || c == 'O') && size == 0;
            const bool sized =
                (c == 'L' && size == 46) || (c == 'A' && size == 30) || (c == 'J' && size == 1);
            EXPECT_EQ(well_formed({.type = type, .payload = std::span(payload).first(size)}),
                      any_size || empty || sized)
                << c << ' ' << size;
        }
    }
}

// Each decoder takes only its own type at its own size
TEST(SoupBinTcp, DecodersRejectOtherTypesAndSizes) {
    const auto rejects = [](const auto& bytes, auto decode, SoupType other) {
        const SoupPacket packet = packet_in(bytes);
        EXPECT_TRUE(decode(packet).has_value());
        EXPECT_FALSE(decode({.type = other, .payload = packet.payload}).has_value());
        const auto shorter = packet.payload.first(packet.payload.size() - 1);
        EXPECT_FALSE(decode({.type = packet.type, .payload = shorter}).has_value());
        std::vector<std::byte> longer(packet.payload.begin(), packet.payload.end());
        longer.push_back(std::byte{'1'});
        EXPECT_FALSE(decode({.type = packet.type, .payload = longer}).has_value());
        EXPECT_FALSE(decode({.type = packet.type, .payload = {}}).has_value());
    };
    rejects(encoded(login), decode_login_request, SoupType::login_accepted);
    rejects(encoded(LoginAccepted{.next_sequence = 1, .session = epoch7_thread1}),
            decode_login_accepted, SoupType::login_request);
    rejects(encoded(LoginRejected{.reason = LoginRejectReason::not_authorized}),
            decode_login_rejected, SoupType::sequenced);
}

testkit::Gen<LoginRequest> any_login_request() {
    return {[](testkit::Source& s) {
        return LoginRequest{.next_sequence = u64(s),
                            .username = text<6>(s),
                            .password = text<10>(s),
                            .session = text<10>(s)};
    }};
}

DARKSTAR_PROPERTY(SoupBinTcp, LoginRequestRoundTrips, any_login_request(),
                  [](const LoginRequest& v) {
    const auto bytes = encoded(v);
    return decode_login_request(packet_in(bytes)) == v;
});

testkit::Gen<LoginAccepted> any_login_accepted() {
    return {[](testkit::Source& s) {
        return LoginAccepted{.next_sequence = u64(s), .session = text<10>(s)};
    }};
}

DARKSTAR_PROPERTY(SoupBinTcp, LoginAcceptedRoundTrips, any_login_accepted(),
                  [](const LoginAccepted& v) {
    const auto bytes = encoded(v);
    return decode_login_accepted(packet_in(bytes)) == v;
});

DARKSTAR_PROPERTY(SoupBinTcp, LoginRejectedRoundTrips,
                  (testkit::Gen<LoginRejected>{[](testkit::Source& s) {
                      return LoginRejected{.reason = code<LoginRejectReason>(s)};
                  }}),
                  [](const LoginRejected& v) {
    const auto bytes = encoded(v);
    return decode_login_rejected(packet_in(bytes)) == v;
});

DARKSTAR_PROPERTY(SoupBinTcp, DataRoundTrips, testkit::bytes(max_payload),
                  [](const std::vector<std::byte>& payload) {
    return std::ranges::all_of(
        std::array{SoupType::debug, SoupType::sequenced, SoupType::unsequenced},
        [&payload](SoupType type) {
            const auto bytes = encoded_packet(type, payload);
            const SoupPacket packet = packet_in(bytes);
            return packet.type == type && std::ranges::equal(packet.payload, payload);
        });
});

TEST(SoupBinTcp, Renders) {
    EXPECT_EQ(rendered(login),
              "LoginRequest username=\"darkst\" password=hidden session=\"0000000701\" "
              "next_sequence=42");
    EXPECT_EQ(rendered(LoginAccepted{.next_sequence = 7, .session = epoch7_thread1}),
              "LoginAccepted session=\"0000000701\" next_sequence=7");
    EXPECT_EQ(rendered(LoginRejected{.reason = LoginRejectReason::not_authorized}),
              "LoginRejected reason=A");
    const auto payload = bytes_of("order");
    EXPECT_EQ(rendered(SoupPacket{.type = SoupType::unsequenced, .payload = payload}),
              "SoupPacket type=U payload_bytes=5");
}

}  // namespace
}  // namespace darkstar::messages::soup
