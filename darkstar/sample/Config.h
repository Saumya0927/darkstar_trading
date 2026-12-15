#pragma once

#include "darkstar/platform/CorePlan.h"
#include "darkstar/platform/Endpoint.h"

#include <cstdint>
#include <expected>
#include <span>
#include <string>

namespace darkstar::sample {

struct PingConfig {
    platform::Endpoint local;
    platform::Endpoint pong;
    std::uint64_t count;
    std::string path;
    int core;
};

struct PongConfig {
    platform::Endpoint local;
    int core;
};

std::expected<PingConfig, std::string> parse_ping_config(std::span<char* const> args);
std::expected<PongConfig, std::string> parse_pong_config(std::span<char* const> args);

platform::CorePlan ping_cores(const PingConfig& config);
platform::CorePlan pong_cores(const PongConfig& config);

} // namespace darkstar::sample
