#include "darkstar/platform/Runner.h"

#include "darkstar/platform/Assert.h"
#include "darkstar/platform/Machine.h"
#include "darkstar/platform/ProgramMain.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <pthread.h>
#include <sched.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <sys/prctl.h>
#include <sys/signalfd.h>
#include <system_error>
#include <thread>
#include <unistd.h>

namespace darkstar::platform {

namespace {

sigset_t stop_signals() noexcept {
    sigset_t set;
    sigemptyset(&set);
    sigaddset(&set, SIGINT);
    sigaddset(&set, SIGTERM);
    return set;
}

// A descriptor the runner cannot work without: failing to make one ends the process, in every
// build, with the system's reason.
int required(int fd, const char* what) noexcept {
    if (fd < 0) {
        std::fprintf(stderr, "%s failed: %s\n", what, strerrordesc_np(errno));
        std::abort();
    }
    return fd;
}

void watch(int epoll, int fd) {
    epoll_event event{};
    event.events = EPOLLIN;
    event.data.fd = fd;
    if (epoll_ctl(epoll, EPOLL_CTL_ADD, fd, &event) != 0) {
        std::fprintf(stderr, "epoll_ctl failed for fd %d\n", fd);
        std::abort();
    }
}

}  // namespace

namespace detail {

int stop_event(const Program& program) noexcept { return program.stop_event_; }

OffPathWait::OffPathWait(const Program& program, const Clock& clock,
                         const std::vector<int>& wake_fds)
    : clock_(clock), epoll_(required(epoll_create1(EPOLL_CLOEXEC), "epoll_create1")) {
    watch(epoll_, stop_event(program));
    for (const int fd : wake_fds) {
        watch(epoll_, fd);
    }
    // 1 ns timer slack: a 1 ms sleep then ends about 10 us late at p50 instead of 59 us.
    prctl(PR_SET_TIMERSLACK, 1UL, 0UL, 0UL, 0UL);
}

OffPathWait::~OffPathWait() { close(epoll_); }

void OffPathWait::wait(StepResult result) noexcept {
    for (;;) {
        std::uint64_t ns = 1'000'000;
        if (result.kind == StepResult::Kind::wake_at) {
            ns = wait_ns(result.wake, clock_.now(), clock_.ticks_per_second());
            if (ns == 0) {
                return;
            }
        }
        const timespec timeout{static_cast<time_t>(ns / nanoseconds_per_second),
                               static_cast<long>(ns % nanoseconds_per_second)};
        std::array<epoll_event, 8> events{};
        const int n = epoll_pwait2(epoll_, events.data(), static_cast<int>(events.size()), &timeout,
                                   nullptr);
        if (n > 0) {
            return;  // data, or the stop event
        }
        if (n < 0 && errno != EINTR) {
            std::fprintf(stderr, "epoll_pwait2 failed: %s\n", strerrordesc_np(errno));
            std::abort();
        }
        // A timeout, or EINTR after the process was stopped and continued (signal(7)): an idle
        // wait is over, but a wake_at is waited for until the counter reaches it, so a step never
        // comes early even if CLOCK_MONOTONIC was slewed against the counter.
        if (n == 0 && result.kind != StepResult::Kind::wake_at) {
            return;
        }
    }
}

}  // namespace detail

Program::Program() : stop_event_(required(eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK), "eventfd")) {}

Program::~Program() { close(stop_event_); }

void Program::stop(int exit_code) noexcept {
    DARKSTAR_ASSERT(exit_code >= 0 && exit_code <= 255);
    if (exit_code < 0 || exit_code > 255) {
        exit_code = 255;  // a process exit status keeps 8 bits: 256 would read as success
    }
    int unset = -1;
    exit_code_.compare_exchange_strong(unset, exit_code, std::memory_order_acq_rel);
    stopped_.store(true, std::memory_order_release);
    const std::uint64_t one = 1;
    ssize_t rc = 0;
    do {
        rc = write(stop_event_, &one, sizeof one);
    } while (rc < 0 && errno == EINTR);
}

Runner::Runner(Machine& machine) : machine_(machine) {}

Runner::~Runner() = default;

void Runner::register_wake(const void* component, WakeId handle) {
    for (auto& slot : slots_) {
        if (slot->address() == component) {
            slot->wake_fds.push_back(static_cast<int>(handle.value));
            return;
        }
    }
    std::fprintf(stderr, "wake_on for a component this runner does not own\n");
    std::abort();
}

int Runner::run() {
    cpu_set_t allowed;
    CPU_ZERO(&allowed);
    sched_getaffinity(0, sizeof allowed, &allowed);
    for (const auto& slot : slots_) {
        if (slot->core < 0 || slot->core >= CPU_SETSIZE || !CPU_ISSET(slot->core, &allowed)) {
            std::fprintf(stderr, "cannot pin a thread to core %d\n", slot->core);
            return 1;
        }
    }
    // A hot thread spins on its core; anything else scheduled there halts it for milliseconds.
    const std::vector<int>& off_path = machine_.plan().off_path;
    for (const auto& slot : slots_) {
        if (slot->placement != Placement::hot) {
            continue;
        }
        const auto same_core = [&](const auto& other) { return other->core == slot->core; };
        if (std::count_if(slots_.begin(), slots_.end(), same_core) > 1 ||
            std::find(off_path.begin(), off_path.end(), slot->core) != off_path.end()) {
            std::fprintf(stderr, "hot core %d is shared with another thread\n", slot->core);
            return 1;
        }
    }
    const sigset_t signals = stop_signals();
    const int signal_fd = required(signalfd(-1, &signals, SFD_CLOEXEC | SFD_NONBLOCK), "signalfd");
    const int epoll = required(epoll_create1(EPOLL_CLOEXEC), "epoll_create1");
    watch(epoll, signal_fd);
    watch(epoll, program_.stop_event_);

    std::vector<std::thread> threads;
    threads.reserve(slots_.size());
    const auto stop_and_join = [&](int code) {
        program_.stop(code);
        for (auto& thread : threads) {
            thread.join();
        }
        close(epoll);
        close(signal_fd);
    };
    for (auto& slot : slots_) {
        detail::Slot* s = slot.get();
        try {
            threads.emplace_back([this, s] {
                cpu_set_t core;
                CPU_ZERO(&core);
                CPU_SET(static_cast<std::size_t>(s->core), &core);
                if (pthread_setaffinity_np(pthread_self(), sizeof core, &core) != 0) {
                    std::fprintf(stderr, "cannot pin a thread to core %d\n", s->core);
                    program_.stop(1);
                    return;
                }
                s->run_loop(program_, machine_.clock());
            });
        } catch (const std::system_error& e) {
            std::fprintf(stderr, "cannot start a component thread: %s\n", e.what());
            stop_and_join(1);
            return 1;
        }
    }
    while (!stopped_for_main(program_)) {
        std::array<epoll_event, 2> events{};
        const int n = epoll_wait(epoll, events.data(), static_cast<int>(events.size()), -1);
        if (n < 0) {
            if (errno == EINTR) {
                continue;  // the process was stopped and continued: wait again
            }
            std::fprintf(stderr, "epoll_wait failed: %s\n", strerrordesc_np(errno));
            stop_and_join(1);
            return program_.exit_code_.load(std::memory_order_acquire);
        }
        for (int i = 0; i < n; ++i) {
            if (events[static_cast<std::size_t>(i)].data.fd == signal_fd) {
                signalfd_siginfo info{};
                if (read(signal_fd, &info, sizeof info) == static_cast<ssize_t>(sizeof info)) {
                    program_.stop(0);
                }
            }
        }
    }
    for (auto& thread : threads) {
        thread.join();
    }
    close(epoll);
    close(signal_fd);
    return program_.exit_code_.load(std::memory_order_acquire);
}

void block_stop_signals() noexcept {
    const sigset_t signals = stop_signals();
    pthread_sigmask(SIG_BLOCK, &signals, nullptr);
}

void report_usage(const std::string& message) noexcept {
    std::fprintf(stderr, "usage: %s\n", message.c_str());
}

void report_help(const std::string& message) noexcept {
    std::printf("usage: %s\n", message.c_str());
    std::fflush(stdout);
}

void report_failure(const Error& error) noexcept {
    const std::string_view operation = operation_name(error.operation);
    const char* text = error.system == 0 ? nullptr : strerrordesc_np(error.system);
    if (text != nullptr) {
        std::fprintf(stderr, "%.*s: %s\n", static_cast<int>(operation.size()), operation.data(), text);
    } else {
        std::fprintf(stderr, "%.*s failed (error %d)\n", static_cast<int>(operation.size()),
                     operation.data(), error.system);
    }
}

}  // namespace darkstar::platform
