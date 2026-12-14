// The seam's performance budget: each operation against its null control, the bare system call
// or instruction it wraps.
#include "darkstar/platform/File.h"
#include "darkstar/platform/Machine.h"
#include "darkstar/platform/Runner.h"
#include "darkstar/testkit/Bench.h"
#include "darkstar/testkit/Stopwatch.h"

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <ctime>
#include <fcntl.h>
#include <future>
#include <thread>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <optional>
#include <string>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <unistd.h>
#include <vector>
#include <x86intrin.h>

namespace {

// A benchmark whose runner refuses to start would measure nothing; stop loudly instead.
void must_run(darkstar::platform::Runner& runner) {
    if (const int code = runner.run(); code != 0) {
        std::fprintf(stderr, "the runner stopped with exit code %d\n", code);
        std::abort();
    }
}

using namespace darkstar::platform;
using namespace darkstar::testkit;

// File helpers on core 4, off the measured core 5, as production keeps them off the hot cores.
Machine& machine() {
    static Machine m{CorePlan{{4}}};
    return m;
}

volatile std::uint64_t sink = 0;

// clock_now: Clock::now() against a bare rdtsc, 1,000 reads per sample.
void clock_now(std::span<double> samples) {
    Clock& clock = machine().clock();
    for (double& s : samples) {
        const std::uint64_t start = ticks_start();
        std::uint64_t sum = 0;
        for (int i = 0; i < 1000; ++i) {
            sum += clock.now();
        }
        s = ticks_to_ns(ticks_stop() - start) / 1000;
        sink = sum;
    }
}

void bare_rdtsc(std::span<double> samples) {
    for (double& s : samples) {
        const std::uint64_t start = ticks_start();
        std::uint64_t sum = 0;
        for (int i = 0; i < 1000; ++i) {
            sum += __rdtsc();
        }
        s = ticks_to_ns(ticks_stop() - start) / 1000;
        sink = sum;
    }
}

// receive_batch: 32 datagrams of 60 bytes waiting, received in one call, ns per packet.
constexpr std::size_t batch = 32;

struct Loopback {
    UdpSocket in = *machine().udp(Endpoint{0x7F000001, 0});
    UdpSocket out = *machine().udp(Endpoint{0x7F000001, 0});
    void fill() {
        const std::array<std::byte, 60> payload{};
        for (std::size_t i = 0; i < batch; ++i) {
            (void)out.send(in.local(), payload);
        }
    }
};

void receive_batch(std::span<double> samples) {
    static Loopback pair;
    std::vector<std::array<std::byte, 2048>> storage(batch);
    std::array<Datagram, batch> slots{};
    for (double& s : samples) {
        pair.fill();
        for (std::size_t i = 0; i < batch; ++i) {
            slots[i].buffer = storage[i];
        }
        const std::uint64_t start = ticks_start();
        const auto got = pair.in.receive_batch(slots);
        s = ticks_to_ns(ticks_stop() - start) / static_cast<double>(got ? *got : 1);
    }
}

// Drains a socket outside the timed region, so every timed send finds room in its buffer.
void drain(UdpSocket& socket) {
    std::vector<std::array<std::byte, 2048>> storage(batch);
    std::array<Datagram, batch> slots{};
    for (std::size_t i = 0; i < batch; ++i) {
        slots[i].buffer = storage[i];
    }
    while (socket.receive_batch(slots).value_or(0) > 0) {
    }
}

// 32 sends of 60 bytes over loopback per sample, per send.
void send(std::span<double> samples) {
    static Loopback pair;
    const std::array<std::byte, 60> payload{};
    const Endpoint to = pair.in.local();
    for (double& s : samples) {
        drain(pair.in);
        const std::uint64_t start = ticks_start();
        for (std::size_t i = 0; i < batch; ++i) {
            sink = sink + static_cast<std::uint64_t>(pair.out.send(to, payload).value_or(false));
        }
        s = ticks_to_ns(ticks_stop() - start) / static_cast<double>(batch);
    }
}

// The same sends as a bare sendto with the address built once.
void bare_sendto(std::span<double> samples) {
    static Loopback pair;
    const std::array<std::byte, 60> payload{};
    const int fd = static_cast<int>(pair.out.wake_id().value);
    sockaddr_in to{};
    to.sin_family = AF_INET;
    to.sin_port = htons(pair.in.local().port);
    to.sin_addr.s_addr = htonl(pair.in.local().address);
    for (double& s : samples) {
        drain(pair.in);
        const std::uint64_t start = ticks_start();
        for (std::size_t i = 0; i < batch; ++i) {
            sink = sink + static_cast<std::uint64_t>(sendto(fd, payload.data(), payload.size(), 0,
                                                            reinterpret_cast<const sockaddr*>(&to),
                                                            sizeof to));
        }
        s = ticks_to_ns(ticks_stop() - start) / static_cast<double>(batch);
    }
}

// The same sends from a socket connected to the receiver, through the seam.
void connected_send(std::span<double> samples) {
    static Loopback pair;
    static const bool connected = pair.out.connect(pair.in.local()).has_value();
    if (!connected) {
        std::abort();
    }
    const std::array<std::byte, 60> payload{};
    for (double& s : samples) {
        drain(pair.in);
        const std::uint64_t start = ticks_start();
        for (std::size_t i = 0; i < batch; ++i) {
            sink = sink + static_cast<std::uint64_t>(pair.out.send(payload).value_or(false));
        }
        s = ticks_to_ns(ticks_stop() - start) / static_cast<double>(batch);
    }
}

// The same connected sends as a bare send.
void bare_connected_send(std::span<double> samples) {
    static Loopback pair;
    static const bool connected = pair.out.connect(pair.in.local()).has_value();
    if (!connected) {
        std::abort();
    }
    const std::array<std::byte, 60> payload{};
    const int fd = static_cast<int>(pair.out.wake_id().value);
    for (double& s : samples) {
        drain(pair.in);
        const std::uint64_t start = ticks_start();
        for (std::size_t i = 0; i < batch; ++i) {
            sink = sink + static_cast<std::uint64_t>(::send(fd, payload.data(), payload.size(), 0));
        }
        s = ticks_to_ns(ticks_stop() - start) / static_cast<double>(batch);
    }
}

// The bare call, optionally followed by the same per datagram reads the seam does: the kernel
// timestamp from the control message and the source address.
void recvmmsg_then(std::span<double> samples, bool parse) {
    static Loopback pair;
    const int fd = static_cast<int>(pair.in.wake_id().value);
    std::vector<std::array<std::byte, 2048>> storage(batch);
    std::array<mmsghdr, batch> messages{};
    std::array<iovec, batch> vectors{};
    std::array<sockaddr_in, batch> sources{};
    alignas(cmsghdr) std::array<std::array<unsigned char, 64>, batch> control{};
    for (double& s : samples) {
        pair.fill();
        for (std::size_t i = 0; i < batch; ++i) {
            vectors[i] = iovec{storage[i].data(), storage[i].size()};
            messages[i].msg_hdr = msghdr{&sources[i], sizeof(sockaddr_in), &vectors[i], 1,
                                         control[i].data(), control[i].size(), 0};
        }
        const std::uint64_t start = ticks_start();
        const int got = recvmmsg(fd, messages.data(), batch, MSG_DONTWAIT, nullptr);
        if (parse) {
            for (int i = 0; i < got; ++i) {
                msghdr& h = messages[static_cast<std::size_t>(i)].msg_hdr;
                for (cmsghdr* c = CMSG_FIRSTHDR(&h); c != nullptr; c = CMSG_NXTHDR(&h, c)) {
                    if (c->cmsg_level == SOL_SOCKET && c->cmsg_type == SCM_TIMESTAMPNS) {
                        timespec ts{};
                        std::memcpy(&ts, CMSG_DATA(c), sizeof ts);
                        sink = sink + static_cast<std::uint64_t>(ts.tv_nsec);
                    }
                }
                sink = sink + ntohl(sources[static_cast<std::size_t>(i)].sin_addr.s_addr);
            }
        }
        s = ticks_to_ns(ticks_stop() - start) / (got > 0 ? got : 1);
    }
}

void bare_recvmmsg(std::span<double> samples) { recvmmsg_then(samples, false); }

// The same work as the seam inside the timed region: build each header, call, read each
// timestamp and source. The fair control for receive_batch.
void recvmmsg_built_and_parsed(std::span<double> samples) {
    static Loopback pair;
    const int fd = static_cast<int>(pair.in.wake_id().value);
    std::vector<std::array<std::byte, 2048>> storage(batch);
    std::array<mmsghdr, batch> messages{};
    std::array<iovec, batch> vectors{};
    std::array<sockaddr_in, batch> sources{};
    alignas(cmsghdr) std::array<std::array<unsigned char, 64>, batch> control{};
    for (double& s : samples) {
        pair.fill();
        const std::uint64_t start = ticks_start();
        for (std::size_t i = 0; i < batch; ++i) {
            vectors[i] = iovec{storage[i].data(), storage[i].size()};
            messages[i] = mmsghdr{};
            messages[i].msg_hdr = msghdr{&sources[i], sizeof(sockaddr_in), &vectors[i], 1,
                                         control[i].data(), control[i].size(), 0};
        }
        const int got = recvmmsg(fd, messages.data(), batch, MSG_DONTWAIT, nullptr);
        for (int i = 0; i < got; ++i) {
            msghdr& h = messages[static_cast<std::size_t>(i)].msg_hdr;
            for (cmsghdr* c = CMSG_FIRSTHDR(&h); c != nullptr; c = CMSG_NXTHDR(&h, c)) {
                if (c->cmsg_level == SOL_SOCKET && c->cmsg_type == SCM_TIMESTAMPNS) {
                    timespec ts{};
                    std::memcpy(&ts, CMSG_DATA(c), sizeof ts);
                    sink = sink + static_cast<std::uint64_t>(ts.tv_nsec);
                }
            }
            sink = sink + ntohl(sources[static_cast<std::size_t>(i)].sin_addr.s_addr);
        }
        s = ticks_to_ns(ticks_stop() - start) / (got > 0 ? got : 1);
    }
}

// Polling a socket with nothing waiting, 100 calls per sample: what a hot component pays while idle.
void empty_poll(std::span<double> samples) {
    static Loopback pair;
    std::vector<std::array<std::byte, 2048>> storage(batch);
    std::array<Datagram, batch> slots{};
    for (std::size_t i = 0; i < batch; ++i) {
        slots[i].buffer = storage[i];
    }
    for (double& s : samples) {
        const std::uint64_t start = ticks_start();
        for (int i = 0; i < 100; ++i) {
            sink = sink + pair.in.receive_batch(slots).value_or(0);
        }
        s = ticks_to_ns(ticks_stop() - start) / 100;
    }
}

// The bare call with its headers built once, outside the timed region: the floor for a poll.
void empty_poll_bare(std::span<double> samples) {
    static Loopback pair;
    const int fd = static_cast<int>(pair.in.wake_id().value);
    std::vector<std::array<std::byte, 2048>> storage(batch);
    std::array<mmsghdr, batch> messages{};
    std::array<iovec, batch> vectors{};
    std::array<sockaddr_in, batch> sources{};
    alignas(cmsghdr) std::array<std::array<unsigned char, 64>, batch> control{};
    for (std::size_t i = 0; i < batch; ++i) {
        vectors[i] = iovec{storage[i].data(), storage[i].size()};
        messages[i].msg_hdr = msghdr{&sources[i], sizeof(sockaddr_in), &vectors[i], 1,
                                     control[i].data(), control[i].size(), 0};
    }
    for (double& s : samples) {
        const std::uint64_t start = ticks_start();
        for (int i = 0; i < 100; ++i) {
            sink = sink + static_cast<std::uint64_t>(recvmmsg(fd, messages.data(), batch, MSG_DONTWAIT, nullptr));
        }
        s = ticks_to_ns(ticks_stop() - start) / 100;
    }
}
void recvmmsg_parsed(std::span<double> samples) { recvmmsg_then(samples, true); }

// hot_pass: the runner's hot loop around an empty step against a bare loop, ns per pass.
struct Empty {
    Program& program;
    std::uint64_t& steps;
    std::uint64_t limit;
    StepResult step() {
        asm volatile("" ::: "memory");  // keeps the bare loop from being folded away
        if (++steps == limit) {
            program.stop(0);
        }
        return {StepResult::Kind::worked, 0};
    }
};

constexpr std::uint64_t passes = 10'000'000;

void hot_pass(std::span<double> samples) {
    for (double& s : samples) {
        Runner runner{machine()};
        std::uint64_t steps = 0;
        runner.emplace<Empty>(Placement::hot, sched_getcpu(), runner.program(), steps, passes);
        const std::uint64_t start = ticks_start();
        must_run(runner);
        s = ticks_to_ns(ticks_stop() - start) / static_cast<double>(steps);
    }
}

// The same component on the heap, its counter in memory as the runner's is, stepped without the
// stop check: the difference is what the hot loop adds.
void bare_loop(std::span<double> samples) {
    for (double& s : samples) {
        Runner runner{machine()};
        auto steps = std::make_unique<std::uint64_t>(0);
        auto empty = std::make_unique<Empty>(Empty{runner.program(), *steps, passes});
        asm volatile("" : : "r"(empty.get()) : "memory");  // the component escapes, as in the runner
        const std::uint64_t start = ticks_start();
        while (*steps < passes) {
            empty->step();
        }
        s = ticks_to_ns(ticks_stop() - start) / static_cast<double>(*steps);
    }
}

// append and flush use a file on the real disk under build/, never the RAM disk /tmp.
std::string disk_path(const char* name) {
    return std::string(DARKSTAR_BENCH_DIR) + "/" + name + "-" + std::to_string(getpid());
}

void append(std::span<double> samples) {
    const std::string path = disk_path("append");
    auto file = machine().open_file(path, true);
    const std::array<std::byte, 48> record{};
    for (double& s : samples) {
        const std::uint64_t start = ticks_start();
        for (int i = 0; i < 100; ++i) {
            (void)file->append(record);
        }
        s = ticks_to_ns(ticks_stop() - start) / 100;
    }
    unlink(path.c_str());
}

void bare_write(std::span<double> samples) {
    // A second, idle thread, as the subject's process has its flush helper: once a process has
    // several threads, every write takes the file position lock.
    std::promise<void> release;
    std::thread idle([future = release.get_future()]() mutable { future.wait(); });
    const std::string path = disk_path("write");
    const int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_APPEND | O_CLOEXEC, 0644);
    if (fd < 0) {
        std::abort();
    }
    const std::array<std::byte, 48> record{};
    for (double& s : samples) {
        const std::uint64_t start = ticks_start();
        for (int i = 0; i < 100; ++i) {
            sink = static_cast<std::uint64_t>(write(fd, record.data(), record.size()));
        }
        s = ticks_to_ns(ticks_stop() - start) / 100;
    }
    close(fd);
    unlink(path.c_str());
    release.set_value();
    idle.join();
}

void flush_to_durable(std::span<double> samples) {
    const std::string path = disk_path("flush");
    auto file = machine().open_file(path, true);
    const std::array<std::byte, 48> record{};
    for (double& s : samples) {
        (void)file->append(record);
        const std::uint64_t start = ticks_start();
        file->start_flush();
        while (*file->durable() < file->appended()) {
        }
        s = ticks_to_ns(ticks_stop() - start);
    }
    unlink(path.c_str());
}

void bare_fdatasync(std::span<double> samples) {
    const std::string path = disk_path("sync");
    const int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_APPEND | O_CLOEXEC, 0644);
    if (fd < 0) {
        std::abort();
    }
    const std::array<std::byte, 48> record{};
    for (double& s : samples) {
        sink = static_cast<std::uint64_t>(write(fd, record.data(), record.size()));
        const std::uint64_t start = ticks_start();
        fdatasync(fd);
        s = ticks_to_ns(ticks_stop() - start);
    }
    close(fd);
    unlink(path.c_str());
}

// wake_lateness: how late an off path step comes after a wake_at 1 ms ahead.
struct Sleeper {
    Clock& clock;
    Program& program;
    std::span<double> samples;
    std::size_t taken = 0;
    Ticks asked = 0;
    StepResult step() {
        const Ticks now = clock.now();
        if (asked != 0) {
            samples[taken++] = ticks_to_ns(now - asked);
            if (taken == samples.size()) {
                program.stop(0);
                return {StepResult::Kind::idle, 0};
            }
        }
        asked = now + clock.ticks_per_second() / 1000;
        return {StepResult::Kind::wake_at, asked};
    }
};

void wake_lateness(std::span<double> samples) {
    Runner runner{machine()};
    runner.emplace<Sleeper>(Placement::off_path, sched_getcpu(), machine().clock(),
                            runner.program(), samples);
    must_run(runner);
}

void bare_nanosleep(std::span<double> samples) {
    prctl(PR_SET_TIMERSLACK, 1UL, 0UL, 0UL, 0UL);
    for (double& s : samples) {
        const Ticks asked = __rdtsc() + machine().clock().ticks_per_second() / 1000;
        const timespec one_ms{0, 1'000'000};
        clock_nanosleep(CLOCK_MONOTONIC, 0, &one_ms, nullptr);
        s = ticks_to_ns(__rdtsc() - asked);
    }
}

constexpr std::array benches{
    Bench{"clock_now", clock_now, bare_rdtsc, 20'000},
    Bench{"receive_batch", receive_batch, bare_recvmmsg, 20'000},
    Bench{"receive_batch_parsed", receive_batch, recvmmsg_parsed, 20'000},
    Bench{"receive_batch_fair", receive_batch, recvmmsg_built_and_parsed, 20'000},
    Bench{"empty_poll", empty_poll, empty_poll_bare, 5'000},
    Bench{"send", send, bare_sendto, 5'000},
    Bench{"connected_send", connected_send, bare_connected_send, 5'000},
    Bench{"connected_vs_unconnected", connected_send, send, 5'000},
    Bench{"hot_pass", hot_pass, bare_loop, 30},
    Bench{"append", append, bare_write, 2'000},
    Bench{"flush_to_durable", flush_to_durable, bare_fdatasync, 500},
    Bench{"wake_lateness", wake_lateness, bare_nanosleep, 2'000},
};

}  // namespace

int main(int argc, char** argv) { return bench_main(argc, argv, benches); }
