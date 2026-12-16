// The ping pair as the two programs a user runs, on loopback.
#include "darkstar/platform/Machine.h"
#include "darkstar/sample/Messages.h"
#include "darkstar/testkit/Cores.h"
#include "darkstar/testkit/RunProgram.h"

#include <gtest/gtest.h>

#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>

#include <array>
#include <chrono>
#include <cstdint>
#include <ctime>
#include <span>
#include <string>
#include <vector>

extern char** environ;  // NOLINT(readability-redundant-declaration): posix_spawn's environment

namespace darkstar::tests {
namespace {

using std::chrono::milliseconds;
using std::chrono::seconds;

constexpr std::uint32_t loopback = 0x7F000001;

void pause_1ms() {
    timespec pause{.tv_sec = 0, .tv_nsec = 1'000'000};
    nanosleep(&pause, nullptr);
}

// A started program. A failed assertion returns from the test early, so the destructor kills and
// reaps whatever is still running: no program outlives its test or holds ctest's output open.
class Child {
public:
    Child(const std::string& program, std::vector<std::string> args) {
        std::vector<char*> argv;
        argv.push_back(const_cast<char*>(program.c_str()));  // NOLINT(cppcoreguidelines-pro-type-const-cast)
        for (auto& arg : args) {
            argv.push_back(arg.data());
        }
        argv.push_back(nullptr);
        if (posix_spawn(&pid_, program.c_str(), nullptr, nullptr, argv.data(), environ) != 0) {
            pid_ = -1;
        }
    }
    Child(const Child&) = delete;
    Child& operator=(const Child&) = delete;
    ~Child() {
        if (pid_ > 0) {
            kill(pid_, SIGKILL);
            waitpid(pid_, nullptr, 0);
        }
    }

    [[nodiscard]] bool started() const { return pid_ > 0; }
    void signal(int number) const { kill(pid_, number); }

    // The exit code, or -1 if the program is still running after `limit`, a bound on a hang only.
    int exit_code(milliseconds limit) {
        const auto give_up = std::chrono::steady_clock::now() + limit;
        int status = 0;
        while (waitpid(pid_, &status, WNOHANG) != pid_) {
            if (std::chrono::steady_clock::now() > give_up) {
                return -1;
            }
            pause_1ms();
        }
        pid_ = -1;
        return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
    }

private:
    pid_t pid_ = -1;
};

// A port that was free a moment ago: bound to port 0, read, and released.
std::uint16_t free_port(platform::Machine& machine) {
    const auto socket = machine.udp(platform::Endpoint{.address = loopback, .port = 0});
    return socket ? socket->local().port : 0;
}

// Pings sent before pong binds its port are lost, so wait until pong answers one; probing never
// holds pong's port, which would make pong's own bind fail.
bool wait_until_answering(platform::Machine& machine, std::uint16_t port) {
    auto probe = machine.udp(platform::Endpoint{.address = loopback, .port = 0});
    if (!probe) {
        return false;
    }
    const auto ping = sample::encode_ping(sample::PingMessage{.sequence = 0, .sent = 0});
    std::array<std::byte, 64> storage{};
    std::array<platform::Datagram, 1> slots{};
    for (int attempt = 0; attempt < 5'000; ++attempt) {
        (void)probe->send(platform::Endpoint{.address = loopback, .port = port}, ping);
        pause_1ms();
        slots[0].buffer = storage;
        if (const auto received = probe->receive_batch(slots); received && *received == 1) {
            return true;
        }
    }
    return false;
}

std::string endpoint(std::uint16_t port) { return "127.0.0.1:" + std::to_string(port); }

TEST(PingPair, ThousandPingsOnLoopback) {
    platform::Machine machine{platform::CorePlan{.off_path = {testkit::first_allowed_core()}}};
    const std::string core = std::to_string(testkit::first_allowed_core());
    const std::uint16_t port = free_port(machine);
    ASSERT_NE(port, 0);
    Child pong(DARKSTAR_PONG, {"--local", endpoint(port), "--core", core});
    ASSERT_TRUE(pong.started());
    ASSERT_TRUE(wait_until_answering(machine, port));

    const std::string path = testkit::scratch_path("pings.bin");
    Child ping(DARKSTAR_PING, {"--local", endpoint(0), "--pong", endpoint(port), "--count", "1000", "--out", path,
                               "--core", core});
    ASSERT_TRUE(ping.started());
    EXPECT_EQ(ping.exit_code(seconds(60)), 0);
    pong.signal(SIGTERM);
    EXPECT_EQ(pong.exit_code(seconds(10)), 0);

    const auto file = machine.open_file(path, false);
    ASSERT_TRUE(file);
    ASSERT_EQ(file->appended(), 1000 * sample::record_bytes);
    std::vector<std::byte> bytes(file->appended());
    ASSERT_EQ(file->read(0, bytes), bytes.size());
    for (std::uint64_t i = 0; i < 1000; ++i) {
        const auto record = sample::decode_record(std::span(bytes).subspan(i * sample::record_bytes, sample::record_bytes));
        // A record that does not decode reads as a sequence number no ping has.
        EXPECT_EQ(record.value_or(sample::Record{.sequence = ~std::uint64_t{0}}).sequence, i);
    }
}

TEST(PingPair, NoPongNoRecords) {
    platform::Machine machine{platform::CorePlan{.off_path = {testkit::first_allowed_core()}}};
    const std::uint16_t port = free_port(machine);
    ASSERT_NE(port, 0);
    const std::string path = testkit::scratch_path("no_pong.bin");
    Child ping(DARKSTAR_PING, {"--local", endpoint(0), "--pong", endpoint(port), "--count", "50", "--out", path,
                               "--core", std::to_string(testkit::first_allowed_core())});
    ASSERT_TRUE(ping.started());
    EXPECT_EQ(ping.exit_code(seconds(30)), 0);
    const auto file = machine.open_file(path, false);
    ASSERT_TRUE(file);
    EXPECT_EQ(file->appended(), 0U);
}

}  // namespace
}  // namespace darkstar::tests
