// Renders bytes as hexadecimal, 16 a line: the golden machinery's own test.
#include <cstddef>
#include <span>
#include <string>

std::string golden_render(std::span<const std::byte> input) {
    static constexpr char digits[] = "0123456789abcdef";
    std::string out;
    for (std::size_t i = 0; i < input.size(); ++i) {
        const auto b = std::to_integer<unsigned>(input[i]);
        out += digits[b >> 4];
        out += digits[b & 15];
        out += (i % 16 == 15 || i + 1 == input.size()) ? '\n' : ' ';
    }
    return out;
}
