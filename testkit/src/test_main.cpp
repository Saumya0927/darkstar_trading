// The GoogleTest main of every test executable: takes --seed, and prints each test's seed and
// the command that replays it before the test runs, so even a crash leaves them on screen.
#include "darkstar/testkit/Seed.h"

#include <gtest/gtest.h>

#include <charconv>
#include <cstdio>
#include <exception>
#include <string>
#include <string_view>

namespace {

class SeedPrinter final : public testing::EmptyTestEventListener {
public:
    explicit SeedPrinter(std::string program) : program_(std::move(program)) {}
    void OnTestStart(const testing::TestInfo& info) override {
        const std::string name = std::string(info.test_suite_name()) + "." + info.name();
        std::printf("seed %llu replay: %s --gtest_filter=%s --seed=%llu\n",
                    static_cast<unsigned long long>(darkstar::testkit::seed()), program_.c_str(),
                    name.c_str(), static_cast<unsigned long long>(darkstar::testkit::seed()));
        std::fflush(stdout);
    }

private:
    std::string program_;
};

}  // namespace

namespace {

int run(int argc, char** argv) {
    testing::InitGoogleTest(&argc, argv);
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (!arg.starts_with("--seed=")) {
            std::fprintf(stderr, "unknown argument %s\n", argv[i]);
            return 2;
        }
        std::uint64_t value = 0;
        const auto digits = arg.substr(7);
        const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), value);
        if (error != std::errc{} || end != digits.data() + digits.size()) {
            std::fprintf(stderr, "bad seed %s\n", argv[i]);
            return 2;
        }
        darkstar::testkit::force_seed(value);
    }
    testing::UnitTest::GetInstance()->listeners().Append(new SeedPrinter(argv[0]));
    return RUN_ALL_TESTS();
}

}  // namespace

int main(int argc, char** argv) {
    try {
        return run(argc, argv);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "test main failed: %s\n", e.what());
        return 1;
    }
}
