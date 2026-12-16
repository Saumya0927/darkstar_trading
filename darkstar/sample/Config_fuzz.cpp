// Any command line, as words separated by zero bytes: a configuration the parsers accept keeps
// every limit, and written back out it parses to the same values.
#include "darkstar/sample/Config.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace {

using darkstar::platform::Endpoint;

std::string dotted(Endpoint e) {
    return std::to_string(e.address >> 24) + "." + std::to_string((e.address >> 16) & 255) + "." +
           std::to_string((e.address >> 8) & 255) + "." + std::to_string(e.address & 255) + ":" +
           std::to_string(e.port);
}

std::vector<char*> as_args(std::vector<std::string>& words) {
    std::vector<char*> args;
    args.reserve(words.size());
    for (auto& word : words) {
        args.push_back(word.data());
    }
    return args;
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    using namespace darkstar::sample;
    std::vector<std::string> words(1);
    for (std::size_t i = 0; i < size; ++i) {
        if (data[i] == 0) {
            words.emplace_back();
        } else {
            words.back().push_back(static_cast<char>(data[i]));
        }
    }
    if (const auto ping = parse_ping_config(as_args(words))) {
        if (ping->count == 0 || ping->path.empty() || ping->pong.port == 0 || ping->core < 0 || ping->core > 1023) {
            __builtin_trap();
        }
        std::vector<std::string> again{"--local", dotted(ping->local), "--pong", dotted(ping->pong), "--count",
                                       std::to_string(ping->count), "--out", ping->path, "--core",
                                       std::to_string(ping->core)};
        const auto reparsed = parse_ping_config(as_args(again));
        if (!reparsed || reparsed->local != ping->local || reparsed->pong != ping->pong ||
            reparsed->count != ping->count || reparsed->path != ping->path || reparsed->core != ping->core) {
            __builtin_trap();
        }
    }
    if (const auto pong = parse_pong_config(as_args(words))) {
        if (pong->local.port == 0 || pong->core < 0 || pong->core > 1023) {
            __builtin_trap();
        }
        std::vector<std::string> again{"--local", dotted(pong->local), "--core", std::to_string(pong->core)};
        const auto reparsed = parse_pong_config(as_args(again));
        if (!reparsed || reparsed->local != pong->local || reparsed->core != pong->core) {
            __builtin_trap();
        }
    }
    return 0;
}
