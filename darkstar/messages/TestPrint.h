#pragma once

#include "darkstar/messages/Text.h"

#include <array>
#include <span>
#include <string_view>

namespace darkstar::messages {

// GoogleTest prints a failing struct as its rendered line; the stream type is deduced so no
// stream header is needed here
template <class T, class Out>
    requires requires(const T& value, std::span<char> line) { render(value, line); }
void PrintTo(const T& value, Out* out) {
    std::array<char, 512> line{};
    *out << std::string_view(line.data(), render(value, line));
}

// GoogleTest finds it by argument lookup, which searches only the struct's own namespace
namespace itch {
using messages::PrintTo;
}

}  // namespace darkstar::messages
