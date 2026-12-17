#include "darkstar/testkit/Golden.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>

namespace darkstar::testkit {
namespace {

void escape(std::string& out, char c) {
    static constexpr char digits[] = "0123456789abcdef";
    switch (c) {
    case '\n': out += "\\n"; return;
    case '\r': out += "\\r"; return;
    case '\t': out += "\\t"; return;
    case '\\': out += "\\\\"; return;
    case '"': out += "\\\""; return;
    default: break;
    }
    const auto byte = static_cast<unsigned char>(c);
    if (byte < 0x20 || byte >= 0x7F) {
        out += "\\x";
        out += digits[byte >> 4];
        out += digits[byte & 15];
    } else {
        out += c;
    }
}

// The line starting at `start`, quoted and escaped, through its newline or the end of the text.
std::string show_line(std::string_view text, std::size_t start) {
    if (start >= text.size()) {
        return "end of file";
    }
    std::string out = "\"";
    std::size_t at = start;
    while (at < text.size()) {
        escape(out, text[at]);
        if (text[at++] == '\n') {
            return out + "\"";
        }
    }
    return out + "\" then end of file";
}

}  // namespace

std::string golden_diff(std::string_view actual, std::string_view expected) {
    const auto [a, e] = std::ranges::mismatch(actual, expected);
    if (a == actual.end() && e == expected.end()) {
        return {};
    }
    const auto at = static_cast<std::size_t>(a - actual.begin());
    const std::string_view same = actual.substr(0, at);
    const std::size_t line = 1 + static_cast<std::size_t>(std::ranges::count(same, '\n'));
    const std::size_t last_newline = same.rfind('\n');
    const std::size_t line_start = last_newline == std::string_view::npos ? 0 : last_newline + 1;
    return "first difference at line " + std::to_string(line) + ", column " + std::to_string(at - line_start + 1) +
           "\n  expected: " + show_line(expected, line_start) + "\n  actual:   " + show_line(actual, line_start) +
           "\n";
}

}  // namespace darkstar::testkit
