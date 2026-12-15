#include "darkstar/sample/Config.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace darkstar::sample {
namespace {

constexpr std::string_view ping_usage =
    "ping --local a.b.c.d:port --pong a.b.c.d:port --count n --out path --core c";
constexpr std::string_view pong_usage = "pong --local a.b.c.d:port --core c";

std::vector<char*> as_args(std::vector<std::string>& words) {
    std::vector<char*> args;
    args.reserve(words.size());
    for (auto& word : words) {
        args.push_back(word.data());
    }
    return args;
}

std::expected<PingConfig, std::string> parse_ping(std::vector<std::string> words) {
    return parse_ping_config(as_args(words));
}

std::expected<PongConfig, std::string> parse_pong(std::vector<std::string> words) {
    return parse_pong_config(as_args(words));
}

std::vector<std::string> ping_words() {
    return {"--local", "127.0.0.1:9000", "--pong", "127.0.0.1:9001", "--count", "10",
            "--out", "pings.bin", "--core", "3"};
}

bool mentions(const std::string& message, const std::string& text) {
    return message.find(text) != std::string::npos;
}

TEST(Config, PingReadsEveryOption) {
    const auto config = parse_ping({"--local", "127.0.0.1:9000", "--pong", "10.0.0.2:9001",
                                    "--count", "1000", "--out", "pings.bin", "--core", "3"});
    ASSERT_TRUE(config) << config.error();
    EXPECT_EQ(config->local, (platform::Endpoint{.address = 0x7F000001, .port = 9000}));
    EXPECT_EQ(config->pong, (platform::Endpoint{.address = 0x0A000002, .port = 9001}));
    EXPECT_EQ(config->count, 1000U);
    EXPECT_EQ(config->path, "pings.bin");
    EXPECT_EQ(config->core, 3);
}

TEST(Config, LimitsAreAccepted) {
    const auto highest = parse_ping({"--local", "0.0.0.0:0", "--pong", "255.255.255.255:65535",
                                     "--count", "18446744073709551615", "--out", "p", "--core", "1023"});
    ASSERT_TRUE(highest) << highest.error();
    EXPECT_EQ(highest->local, (platform::Endpoint{.address = 0, .port = 0}));
    EXPECT_EQ(highest->pong, (platform::Endpoint{.address = 0xFFFFFFFF, .port = 65535}));
    EXPECT_EQ(highest->count, 18446744073709551615U);
    EXPECT_EQ(highest->core, 1023);

    const auto lowest = parse_ping({"--local", "127.0.0.1:9000", "--pong", "1.2.3.4:1",
                                    "--count", "1", "--out", "p", "--core", "0"});
    ASSERT_TRUE(lowest) << lowest.error();
    EXPECT_EQ(lowest->pong, (platform::Endpoint{.address = 0x01020304, .port = 1}));
    EXPECT_EQ(lowest->count, 1U);
    EXPECT_EQ(lowest->core, 0);
}

TEST(Config, MalformedEndpointIsRejected) {
    for (const char* bad : {"127.0.0.1", "127.0.0:9000", "127.0.0.1.5:9000", "127.0.0.256:9000",
                            "127.0.0.1:65536", "127.0.0.1:", "127..0.1:9000", "localhost:9000",
                            "-1.0.0.1:9000", " 127.0.0.1:9000", "127.0.0.1x:9000", "127.0.0.1:9000x",
                            "127.0.0.010:9000", "010.0.0.1:9000", "127.0.0.00:9000"}) {
        EXPECT_FALSE(parse_ping({"--local", bad, "--pong", "127.0.0.1:9001", "--count", "10",
                                 "--out", "pings.bin", "--core", "3"}))
            << bad;
    }
}

TEST(Config, EachMissingOptionIsNamed) {
    const auto full = ping_words();
    for (std::size_t i = 0; i < full.size(); i += 2) {
        auto words = full;
        const auto at = words.begin() + static_cast<std::ptrdiff_t>(i);
        words.erase(at, at + 2);
        const auto config = parse_ping(words);
        ASSERT_FALSE(config) << full[i];
        EXPECT_TRUE(mentions(config.error(), "missing " + full[i])) << config.error();
    }
}

TEST(Config, BadValuesAreNamed) {
    const std::vector<std::pair<std::string, std::string>> bad{
        {"--local", "127.0.0.256:9000"}, {"--pong", "127.0.0.1:0"}, {"--count", "0"}, {"--count", "ten"},
        {"--out", ""}, {"--core", "1024"}, {"--core", "-1"}};
    for (const auto& [name, value] : bad) {
        auto words = ping_words();
        *(std::ranges::find(words, name) + 1) = value;
        const auto config = parse_ping(words);
        ASSERT_FALSE(config) << name << " " << value;
        const std::string problem = std::string("bad value for ").append(name).append(": ").append(value);
        EXPECT_TRUE(mentions(config.error(), problem)) << config.error();
    }
}

TEST(Config, UnknownOptionIsRejected) {
    auto words = ping_words();
    words.insert(words.end(), {"--speed", "fast"});
    const auto config = parse_ping(words);
    ASSERT_FALSE(config);
    EXPECT_EQ(config.error(), std::string(ping_usage) + "\nunknown option --speed");
}

TEST(Config, OptionWithoutValueIsRejected) {
    const auto last = parse_ping({"--local", "127.0.0.1:9000", "--pong", "127.0.0.1:9001", "--count", "10",
                                  "--out", "pings.bin", "--core"});
    ASSERT_FALSE(last);
    EXPECT_TRUE(mentions(last.error(), "--core needs a value")) << last.error();

    const auto followed_by_option = parse_ping({"--local", "127.0.0.1:9000", "--pong", "127.0.0.1:9001",
                                                "--count", "10", "--out", "--core", "3"});
    ASSERT_FALSE(followed_by_option);
    EXPECT_TRUE(mentions(followed_by_option.error(), "--out needs a value")) << followed_by_option.error();
}

TEST(Config, RepeatedOptionIsRejected) {
    auto words = ping_words();
    words.insert(words.begin(), {"--local", "127.0.0.256:9000"});
    const auto config = parse_ping(words);
    ASSERT_FALSE(config);
    EXPECT_TRUE(mentions(config.error(), "--local given twice")) << config.error();
}

TEST(Config, HelpGivesTheUsage) {
    const auto ping = parse_ping({"--help"});
    const auto pong = parse_pong({"--help"});
    ASSERT_FALSE(ping);
    ASSERT_FALSE(pong);
    EXPECT_EQ(ping.error(), ping_usage);
    EXPECT_EQ(pong.error(), pong_usage);
}

TEST(Config, PongReadsEveryOption) {
    const auto config = parse_pong({"--local", "127.0.0.1:9001", "--core", "4"});
    ASSERT_TRUE(config) << config.error();
    EXPECT_EQ(config->local, (platform::Endpoint{.address = 0x7F000001, .port = 9001}));
    EXPECT_EQ(config->core, 4);
}

TEST(Config, PongRejectsWhatPingRejects) {
    EXPECT_FALSE(parse_pong({"--core", "4"}));
    EXPECT_FALSE(parse_pong({"--local", "127.0.0.1:9001"}));
    EXPECT_FALSE(parse_pong({"--local", "127.0.0.1:0", "--core", "4"}));
    EXPECT_FALSE(parse_pong({"--local", "127.0.0.1:9001", "--core", "4", "--speed", "fast"}));
    EXPECT_FALSE(parse_pong({"--local", "127.0.0.1:9001", "--core"}));
    EXPECT_FALSE(parse_pong({"--local", "127.0.0.1:9001", "--core", "4", "--core", "5"}));
}

TEST(Config, EachProgramRunsOffPathOnItsCore) {
    const auto ping = parse_ping(ping_words());
    const auto pong = parse_pong({"--local", "127.0.0.1:9001", "--core", "4"});
    ASSERT_TRUE(ping && pong);
    EXPECT_EQ(ping_cores(*ping).off_path, std::vector<int>{3});
    EXPECT_EQ(pong_cores(*pong).off_path, std::vector<int>{4});
}

} // namespace
} // namespace darkstar::sample
