#include "darkstar/sample/Config.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <limits>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace darkstar::sample {
namespace {

constexpr std::string_view ping_usage =
    "ping --local a.b.c.d:port --pong a.b.c.d:port --count n --out path --core c";
constexpr std::string_view pong_usage = "pong --local a.b.c.d:port --core c";

constexpr std::array<std::string_view, 5> ping_options{"--local", "--pong", "--count", "--out", "--core"};
constexpr std::array<std::string_view, 2> pong_options{"--local", "--core"};

// The framework pins threads with a cpu_set_t, which holds cores 0 to 1023.
constexpr std::uint64_t max_core = 1023;

std::optional<std::uint64_t> parse_number(std::string_view text, std::uint64_t max) {
    std::uint64_t value = 0;
    const auto [stop, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || stop != text.data() + text.size() || value > max) {
        return std::nullopt;
    }
    return value;
}

std::optional<platform::Endpoint> parse_endpoint(std::string_view text) {
    const auto colon = text.find(':');
    if (colon == std::string_view::npos) {
        return std::nullopt;
    }
    const auto port = parse_number(text.substr(colon + 1), std::numeric_limits<std::uint16_t>::max());
    if (!port) {
        return std::nullopt;
    }
    std::string_view rest = text.substr(0, colon);
    if (std::ranges::count(rest, '.') != 3) {
        return std::nullopt;
    }
    std::uint32_t address = 0;
    for (int part = 0; part < 4; ++part) {
        const auto dot = rest.find('.');
        const std::string_view digits = rest.substr(0, dot);
        // inet_aton reads 010 as octal 8: refuse a leading zero rather than mean another address.
        if (digits.size() > 1 && digits.front() == '0') {
            return std::nullopt;
        }
        const auto octet = parse_number(digits, 255);
        if (!octet) {
            return std::nullopt;
        }
        address = (address << 8) | static_cast<std::uint32_t>(*octet);
        if (dot != std::string_view::npos) {
            rest = rest.substr(dot + 1);
        }
    }
    return platform::Endpoint{.address = address, .port = static_cast<std::uint16_t>(*port)};
}

// An endpoint another program must reach, so the system may not pick its port.
std::optional<platform::Endpoint> parse_fixed_endpoint(std::string_view text) {
    const auto endpoint = parse_endpoint(text);
    if (!endpoint || endpoint->port == 0) {
        return std::nullopt;
    }
    return endpoint;
}

std::optional<std::uint64_t> parse_count(std::string_view text) {
    const auto count = parse_number(text, std::numeric_limits<std::uint64_t>::max());
    if (!count || *count == 0) {
        return std::nullopt;
    }
    return count;
}

std::optional<std::string> parse_path(std::string_view text) {
    if (text.empty()) {
        return std::nullopt;
    }
    return std::string(text);
}

std::optional<int> parse_core(std::string_view text) {
    const auto core = parse_number(text, max_core);
    if (!core) {
        return std::nullopt;
    }
    return static_cast<int>(*core);
}

struct Option {
    std::string_view name;
    std::string_view value;
};

void add_problem(std::string& problems, const std::string& problem) {
    if (!problems.empty()) {
        problems += '\n';
    }
    problems += problem;
}

std::string with_usage(std::string_view usage, const std::string& problems) {
    std::string message(usage);
    if (!problems.empty()) {
        message += '\n';
        message += problems;
    }
    return message;
}

// "--name value" pairs, each name known and given once. Nothing for --help, with no problem.
std::optional<std::vector<Option>> split_options(std::span<char* const> args,
                                                 std::span<const std::string_view> known,
                                                 std::string& problems) {
    std::vector<Option> options;
    for (std::size_t i = 0; i < args.size(); i += 2) {
        const std::string_view name = args[i];
        if (name == "--help") {
            return std::nullopt;
        }
        if (std::ranges::find(known, name) == known.end()) {
            add_problem(problems, "unknown option " + std::string(name));
            return std::nullopt;
        }
        if (std::ranges::find(options, name, &Option::name) != options.end()) {
            add_problem(problems, std::string(name) + " given twice");
            return std::nullopt;
        }
        if (i + 1 == args.size() || std::string_view(args[i + 1]).starts_with("--")) {
            add_problem(problems, std::string(name) + " needs a value");
            return std::nullopt;
        }
        options.push_back(Option{.name = name, .value = args[i + 1]});
    }
    return options;
}

template <class T>
std::optional<T> value_of(std::span<const Option> options, std::string_view name,
                          std::optional<T> (*parse)(std::string_view), std::string& problems) {
    const auto found = std::ranges::find(options, name, &Option::name);
    if (found == options.end()) {
        add_problem(problems, "missing " + std::string(name));
        return std::nullopt;
    }
    auto value = parse(found->value);
    if (!value) {
        add_problem(problems, "bad value for " + std::string(name) + ": " + std::string(found->value));
    }
    return value;
}

} // namespace

std::expected<PingConfig, std::string> parse_ping_config(std::span<char* const> args) {
    std::string problems;
    const auto options = split_options(args, ping_options, problems);
    if (!options) {
        return std::unexpected(with_usage(ping_usage, problems));
    }
    const auto local = value_of(*options, "--local", parse_endpoint, problems);
    const auto pong = value_of(*options, "--pong", parse_fixed_endpoint, problems);
    const auto count = value_of(*options, "--count", parse_count, problems);
    auto path = value_of(*options, "--out", parse_path, problems);
    const auto core = value_of(*options, "--core", parse_core, problems);
    if (!local || !pong || !count || !path || !core) {
        return std::unexpected(with_usage(ping_usage, problems));
    }
    return PingConfig{.local = *local, .pong = *pong, .count = *count, .path = std::move(*path), .core = *core};
}

std::expected<PongConfig, std::string> parse_pong_config(std::span<char* const> args) {
    std::string problems;
    const auto options = split_options(args, pong_options, problems);
    if (!options) {
        return std::unexpected(with_usage(pong_usage, problems));
    }
    const auto local = value_of(*options, "--local", parse_fixed_endpoint, problems);
    const auto core = value_of(*options, "--core", parse_core, problems);
    if (!local || !core) {
        return std::unexpected(with_usage(pong_usage, problems));
    }
    return PongConfig{.local = *local, .core = *core};
}

platform::CorePlan ping_cores(const PingConfig& config) {
    return platform::CorePlan{.off_path = {config.core}};
}

platform::CorePlan pong_cores(const PongConfig& config) {
    return platform::CorePlan{.off_path = {config.core}};
}

} // namespace darkstar::sample
