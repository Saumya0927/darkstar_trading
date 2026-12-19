#pragma once

#include "darkstar/platform/Assert.h"

#include <array>
#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <type_traits>

namespace darkstar::messages {

template <class T>
concept WireInteger = std::unsigned_integral<T> && !std::same_as<T, bool> &&
                      (sizeof(T) == 1 || sizeof(T) == 2 || sizeof(T) == 4 || sizeof(T) == 8);

template <class E>
concept WireCode = std::is_enum_v<E> && !std::same_as<std::underlying_type_t<E>, bool> &&
                   (sizeof(E) == 1 || sizeof(E) == 2);

template <std::size_t Offset, std::size_t Size>
struct Field {
    static constexpr std::size_t offset = Offset;
    static constexpr std::size_t size = Size;
    static constexpr std::size_t end() { return offset + size; }
};

template <WireInteger T, std::size_t Offset>
struct BigEndian : Field<Offset, sizeof(T)> {};

// The value is read into 64 bits because there is no 6 byte integer type
template <std::size_t Offset>
struct BigEndian48 : Field<Offset, 6> {};

template <std::size_t N, std::size_t Offset>
struct Alpha : Field<Offset, N> {};

template <WireCode E, std::size_t Offset>
struct Code : Field<Offset, sizeof(E)> {};

template <WireInteger T, std::size_t Offset>
[[nodiscard]] T read(std::span<const std::byte> message, BigEndian<T, Offset> field) noexcept {
    DARKSTAR_ASSERT(field.end() <= message.size());
    T value;
    std::memcpy(&value, message.data() + Offset, sizeof(T));
    if constexpr (std::endian::native == std::endian::little) {
        value = std::byteswap(value);
    }
    return value;
}

// The value's type comes from the field alone so a narrower integer or a constant converts
template <WireInteger T, std::size_t Offset>
void write(std::span<std::byte> message, BigEndian<T, Offset> field,
           std::type_identity_t<T> value) noexcept {
    DARKSTAR_ASSERT(field.end() <= message.size());
    if constexpr (std::endian::native == std::endian::little) {
        value = std::byteswap(value);
    }
    std::memcpy(message.data() + Offset, &value, sizeof(T));
}

template <std::size_t Offset>
[[nodiscard]] std::uint64_t read(std::span<const std::byte> message, BigEndian48<Offset>) noexcept {
    const std::uint64_t high = read(message, BigEndian<std::uint16_t, Offset>{});
    const std::uint64_t low = read(message, BigEndian<std::uint32_t, Offset + 2>{});
    return (high << 32) | low;
}

template <std::size_t Offset>
void write(std::span<std::byte> message, BigEndian48<Offset>, std::uint64_t value) noexcept {
    DARKSTAR_ASSERT(value >> 48 == 0);
    write(message, BigEndian<std::uint16_t, Offset>{}, static_cast<std::uint16_t>(value >> 32));
    write(message, BigEndian<std::uint32_t, Offset + 2>{}, static_cast<std::uint32_t>(value));
}

template <std::size_t N, std::size_t Offset>
[[nodiscard]] std::array<char, N> read(std::span<const std::byte> message,
                                       Alpha<N, Offset> field) noexcept {
    DARKSTAR_ASSERT(field.end() <= message.size());
    std::array<char, N> text;
    std::memcpy(text.data(), message.data() + Offset, N);
    return text;
}

template <std::size_t N, std::size_t Offset>
void write(std::span<std::byte> message, Alpha<N, Offset> field,
           const std::array<char, N>& text) noexcept {
    DARKSTAR_ASSERT(field.end() <= message.size());
    std::memcpy(message.data() + Offset, text.data(), N);
}

// Any byte converts so a value a newer specification adds still decodes
template <WireCode E, std::size_t Offset>
[[nodiscard]] E read(std::span<const std::byte> message, Code<E, Offset>) noexcept {
    using U = std::make_unsigned_t<std::underlying_type_t<E>>;
    return static_cast<E>(read(message, BigEndian<U, Offset>{}));
}

template <WireCode E, std::size_t Offset>
void write(std::span<std::byte> message, Code<E, Offset>, std::type_identity_t<E> value) noexcept {
    using U = std::make_unsigned_t<std::underlying_type_t<E>>;
    write(message, BigEndian<U, Offset>{}, static_cast<U>(value));
}

}  // namespace darkstar::messages
