#pragma once

#include "darkstar/messages/Fields.h"
#include "darkstar/messages/Text.h"
#include "darkstar/messages/Types.h"

#include "darkstar/testkit/Generators.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>

namespace darkstar::messages {

// GoogleTest prints a failing struct as its rendered line
template <class T, class Out>
    requires requires(const T& value, std::span<char> line) { render(value, line); }
void PrintTo(const T& value, Out* out) {
    std::array<char, longest_line> line{};
    *out << std::string_view(line.data(), render(value, line));
}

// GoogleTest finds it by argument lookup, which searches only the struct's own namespace
namespace itch {
using messages::PrintTo;
}
namespace mold {
using messages::PrintTo;
}
namespace soup {
using messages::PrintTo;
}
namespace ouch {
using messages::PrintTo;
}

}  // namespace darkstar::messages

namespace darkstar::messages::codec_test {

template <std::size_t N>
std::array<std::byte, N> from(const std::array<unsigned char, N>& raw) {
    std::array<std::byte, N> out{};
    for (std::size_t i = 0; i < N; ++i) {
        out[i] = std::byte{raw[i]};
    }
    return out;
}

template <class T>
std::string rendered(const T& value) {
    std::array<char, longest_line> line{};
    return std::string(line.data(), render(value, line));
}

// Starts from bytes that are not zero to show any the encoder leaves out
template <class T>
std::array<std::byte, T::bytes> encoded(const T& value) {
    std::array<std::byte, T::bytes> out;
    out.fill(std::byte{0xFF});
    encode(value, out);
    return out;
}

template <class... T>
constexpr bool plain = ((std::is_trivially_copyable_v<T> && std::is_standard_layout_v<T>) && ...);

template <class T, class Decode>
bool round_trips(const T& value, Decode decode) {
    return decode(encoded(value)) == value;
}

// A decoder returns nothing for any shorter size, one byte more, or a type byte no message uses
template <std::size_t N, class Decode>
void expect_rejects(const std::array<std::byte, N>& message, Decode decode) {
    for (std::size_t size = 0; size < N; ++size) {
        EXPECT_FALSE(decode(std::span(message).first(size)).has_value()) << size;
    }
    std::array<std::byte, N + 1> longer{};
    std::ranges::copy(message, longer.begin());
    EXPECT_FALSE(decode(longer).has_value());
    auto no_type = message;
    no_type[0] = std::byte{'Z'};
    EXPECT_FALSE(decode(no_type).has_value());
}

// Every byte value is read through Code because the lint rejects casting a constant to an enum
template <class E>
std::string defined_bytes() {
    std::string defined;
    for (unsigned value = 0; value < 256; ++value) {
        const std::array<std::byte, 1> byte{std::byte{static_cast<unsigned char>(value)}};
        if (is_defined(read(byte, Code<E, 0>{}))) {
            defined += static_cast<char>(value);
        }
    }
    return defined;
}

// Draws cover each field's whole wire range, and codes and text take any byte
inline std::uint16_t u16(testkit::Source& s) {
    return static_cast<std::uint16_t>(s.draw(1U << 16));
}
inline std::uint32_t u32(testkit::Source& s) {
    return static_cast<std::uint32_t>(s.draw(1ULL << 32));
}
inline std::uint64_t u64(testkit::Source& s) { return s.draw(0); }
inline DayNanos time48(testkit::Source& s) { return DayNanos{s.draw(1ULL << 48)}; }
inline Price price4(testkit::Source& s) {
    return Price{static_cast<std::int64_t>(s.draw(1ULL << 32))};
}
inline DayNanos time64(testkit::Source& s) { return DayNanos{s.draw(0)}; }
inline Price price64(testkit::Source& s) { return Price{static_cast<std::int64_t>(s.draw(0))}; }
inline Price8 price8(testkit::Source& s) { return Price8{static_cast<std::int64_t>(s.draw(0))}; }

template <class E>
E code(testkit::Source& s) {
    return static_cast<E>(static_cast<std::underlying_type_t<E>>(s.draw(1ULL << (8 * sizeof(E)))));
}

template <std::size_t N>
std::array<char, N> text(testkit::Source& s) {
    std::array<char, N> out{};
    for (char& c : out) {
        c = static_cast<char>(s.draw(256));
    }
    return out;
}

}  // namespace darkstar::messages::codec_test
