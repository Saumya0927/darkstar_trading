// A golden test: renders the compiled-in input and compares it with the compiled-in expected text.
#include "darkstar/testkit/Golden.h"
#include "golden_expected.h"
#include "golden_input.h"

#include <cstddef>
#include <cstdio>
#include <span>
#include <string>
#include <string_view>

std::string golden_render(std::span<const std::byte> input);

int main() {
    const std::string actual = golden_render(std::as_bytes(std::span(golden_input)));
    const std::string_view expected(reinterpret_cast<const char*>(golden_expected.data()), golden_expected.size());
    const std::string report = darkstar::testkit::golden_diff(actual, expected);
    if (report.empty()) {
        return 0;
    }
    std::printf("golden %s: %s", DARKSTAR_GOLDEN_NAME, report.c_str());
    std::printf("If the new output is right: scripts/update_golden.sh %s\n", DARKSTAR_GOLDEN_NAME);
    return 1;
}
