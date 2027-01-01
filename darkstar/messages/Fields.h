#pragma once

#include "darkstar/messages/Types.h"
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

template <std::size_t Bytes, std::size_t Offset>
    requires(Bytes == 4 || Bytes == 8)
struct PriceField : Field<Offset, Bytes> {};

template <std::size_t Offset>
struct Price8Field : Field<Offset, 8> {};

template <std::size_t Bytes, std::size_t Offset>
    requires(Bytes == 6 || Bytes == 8)
struct TimeField : Field<Offset, Bytes> {};

// 0 when the fields cover bytes in order with no gap or overlap, else the 1-based position of the
// first field out of place, or one past the last when the length is wrong
template <class... F>
consteval std::size_t tiling_error(std::size_t bytes, F...) noexcept {
    constexpr std::array<std::size_t, sizeof...(F)> offsets{F::offset...};
    constexpr std::array<std::size_t, sizeof...(F)> ends{F::end()...};
    std::size_t at = 0;
    for (std::size_t i = 0; i < sizeof...(F); ++i) {
        if (offsets[i] != at) {
            return i + 1;
        }
        at = ends[i];
    }
    return at == bytes ? 0 : sizeof...(F) + 1;
}

// Copies any number of bytes. memcpy needs real pointers even for none, and an empty span's may
// be null
inline void copy_bytes(std::span<std::byte> out, std::span<const std::byte> from) noexcept {
    DARKSTAR_ASSERT(from.size() <= out.size());
    if (!from.empty()) {
        std::memcpy(out.data(), from.data(), from.size());
    }
}

// $429,496.7295, the most a 4 byte price field holds
inline constexpr std::int64_t largest_price4 = 0xFFFF'FFFF;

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

template <std::size_t Bytes, std::size_t Offset>
[[nodiscard]] Price read(std::span<const std::byte> message, PriceField<Bytes, Offset>) noexcept {
    if constexpr (Bytes == 4) {
        return Price{read(message, BigEndian<std::uint32_t, Offset>{})};
    } else {
        const std::uint64_t raw = read(message, BigEndian<std::uint64_t, Offset>{});
        return Price{std::bit_cast<std::int64_t>(raw)};
    }
}

template <std::size_t Bytes, std::size_t Offset>
void write(std::span<std::byte> message, PriceField<Bytes, Offset>, Price price) noexcept {
    if constexpr (Bytes == 4) {
        DARKSTAR_ASSERT(0 <= price.value && price.value <= largest_price4);
        write(message, BigEndian<std::uint32_t, Offset>{}, static_cast<std::uint32_t>(price.value));
    } else {
        write(message, BigEndian<std::uint64_t, Offset>{},
              std::bit_cast<std::uint64_t>(price.value));
    }
}

template <std::size_t Offset>
[[nodiscard]] Price8 read(std::span<const std::byte> message, Price8Field<Offset>) noexcept {
    return Price8{std::bit_cast<std::int64_t>(read(message, BigEndian<std::uint64_t, Offset>{}))};
}

template <std::size_t Offset>
void write(std::span<std::byte> message, Price8Field<Offset>, Price8 price) noexcept {
    write(message, BigEndian<std::uint64_t, Offset>{}, std::bit_cast<std::uint64_t>(price.value));
}

template <std::size_t Bytes, std::size_t Offset>
[[nodiscard]] DayNanos read(std::span<const std::byte> message, TimeField<Bytes, Offset>) noexcept {
    if constexpr (Bytes == 6) {
        return DayNanos{read(message, BigEndian48<Offset>{})};
    } else {
        return DayNanos{read(message, BigEndian<std::uint64_t, Offset>{})};
    }
}

template <std::size_t Bytes, std::size_t Offset>
void write(std::span<std::byte> message, TimeField<Bytes, Offset>, DayNanos time) noexcept {
    if constexpr (Bytes == 6) {
        write(message, BigEndian48<Offset>{}, time.value);
    } else {
        write(message, BigEndian<std::uint64_t, Offset>{}, time.value);
    }
}

}  // namespace darkstar::messages
