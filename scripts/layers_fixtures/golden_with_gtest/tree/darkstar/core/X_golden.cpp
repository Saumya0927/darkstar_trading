#include <gtest/gtest.h>
#include <cstddef>
#include <span>
#include <string>
std::string golden_render(std::span<const std::byte> input) { return std::string(input.size(), (char)0x41); }
