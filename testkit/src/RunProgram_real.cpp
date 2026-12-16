#include "darkstar/testkit/Cores.h"
#include "darkstar/testkit/RunProgram.h"
#include "darkstar/testkit/ScratchDir.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <mutex>
#include <thread>
#include <unistd.h>

namespace darkstar::testkit {

int run_assembled(const Assembled& assemble, RunOptions) {
    platform::Machine machine{platform::CorePlan{{first_allowed_core()}}};
    platform::Runner runner{machine};
    if (!assemble(machine, runner)) {
        return 101;
    }
    std::mutex mutex;
    std::condition_variable done;
    bool finished = false;
    // Stop a program still running after 30 s with code 100, so it can't hang the test.
    std::thread watchdog([&] {
        std::unique_lock lock(mutex);
        if (!done.wait_for(lock, std::chrono::seconds(30), [&] { return finished; })) {
            runner.program().stop(100);
        }
    });
    const int code = runner.run();
    {
        std::lock_guard lock(mutex);
        finished = true;
    }
    done.notify_one();
    watchdog.join();
    return code;
}

std::uint32_t local_address(const platform::Machine&) { return 0x7F000001; }

std::string scratch_path(std::string_view name) {
    static const ScratchDir dir("darkstar-contract");  // removed when the test program exits
    return dir.file(name);
}

}  // namespace darkstar::testkit
