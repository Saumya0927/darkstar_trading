// Rewrites a golden test's expected file from its input. Run through scripts/update_golden.sh.
#include <cstddef>
#include <cstdio>
#include <span>
#include <string>
#include <vector>

std::string golden_render(std::span<const std::byte> input);

int main() {
    std::FILE* in = std::fopen(DARKSTAR_GOLDEN_INPUT, "rb");
    if (in == nullptr) {
        std::fprintf(stderr, "cannot read %s\n", DARKSTAR_GOLDEN_INPUT);
        return 1;
    }
    std::vector<std::byte> bytes;
    std::byte buffer[65536];
    for (;;) {
        const std::size_t n = std::fread(buffer, 1, sizeof buffer, in);
        bytes.insert(bytes.end(), buffer, buffer + n);
        if (n < sizeof buffer) {
            break;
        }
    }
    const bool read_failed = std::ferror(in) != 0;
    std::fclose(in);
    if (read_failed) {
        std::fprintf(stderr, "cannot read %s\n", DARKSTAR_GOLDEN_INPUT);
        return 1;
    }
    const std::string text = golden_render(bytes);
    std::FILE* out = std::fopen(DARKSTAR_GOLDEN_EXPECTED, "wb");
    if (out == nullptr) {
        std::fprintf(stderr, "cannot write %s\n", DARKSTAR_GOLDEN_EXPECTED);
        return 1;
    }
    const bool written = std::fwrite(text.data(), 1, text.size(), out) == text.size();
    const bool closed = std::fclose(out) == 0;
    if (!written || !closed) {
        std::fprintf(stderr, "cannot write %s\n", DARKSTAR_GOLDEN_EXPECTED);
        return 1;
    }
    std::printf("wrote %s (%zu bytes)\n", DARKSTAR_GOLDEN_EXPECTED, text.size());
    return 0;
}
