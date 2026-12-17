#pragma once

#include <string>
#include <string_view>

namespace darkstar::testkit {

// Where two texts first differ: the line and column, and that line of each with invisible bytes
// escaped. Empty when they are equal.
std::string golden_diff(std::string_view actual, std::string_view expected);

}  // namespace darkstar::testkit
