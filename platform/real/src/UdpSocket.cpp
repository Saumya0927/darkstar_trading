#include "darkstar/platform/UdpSocket.h"

#include "ErrorFromErrno.h"

#include <algorithm>
#include <array>
#include <arpa/inet.h>
#include <cerrno>
#include <ctime>
#include <linux/sock_diag.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#include <utility>

namespace darkstar::platform {
namespace {

constexpr std::size_t max_batch = 32;  // the batch recvmmsg was measured at: 410 ns a datagram
constexpr std::size_t control_size = CMSG_SPACE(sizeof(timespec));

std::int64_t timestamp_of(msghdr& header) noexcept {
    for (cmsghdr* c = CMSG_FIRSTHDR(&header); c != nullptr; c = CMSG_NXTHDR(&header, c)) {
        if (c->cmsg_level == SOL_SOCKET && c->cmsg_type == SCM_TIMESTAMPNS) {
            timespec ts{};
            std::copy_n(CMSG_DATA(c), sizeof ts, reinterpret_cast<unsigned char*>(&ts));
            return ts.tv_sec * 1'000'000'000LL + ts.tv_nsec;
        }
    }
    return 0;
}

sockaddr_in to_address(Endpoint endpoint) noexcept {
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(endpoint.port);
    address.sin_addr.s_addr = htonl(endpoint.address);
    return address;
}

// ICMP can tell a connected socket an earlier datagram was refused; the kernel reports that once, in
// place of the next call's own result, and that call moved nothing. One retry gives its own result.
template <class Call>
auto without_late_report(Call call) noexcept {
    bool retried = false;
    for (;;) {
        const auto result = call();
        if (result >= 0) [[likely]] {
            return result;
        }
        if (errno == EINTR) {
            continue;
        }
        const bool late = errno == ECONNREFUSED || errno == EHOSTUNREACH || errno == ENETUNREACH;
        if (!late || retried) {
            return result;
        }
        retried = true;
    }
}

// false: the kernel's queue is full, so nothing was sent.
std::expected<bool, Error> send_result(ssize_t sent) noexcept {
    if (sent < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK || errno == ENOBUFS) {
            return false;
        }
        return std::unexpected(error_from_errno(errno, Error::Operation::send));
    }
    return true;
}

}  // namespace

// Built once per socket: every header points at its own address, iovec and control buffer. A call
// then only writes the iovecs, and after it restores the lengths the kernel shortened.
struct UdpSocket::Batch {
    std::array<mmsghdr, max_batch> messages{};
    std::array<iovec, max_batch> vectors{};
    std::array<sockaddr_in, max_batch> sources{};
    alignas(cmsghdr) std::array<std::array<unsigned char, control_size>, max_batch> control{};

    Batch() noexcept {
        for (std::size_t i = 0; i < max_batch; ++i) {
            msghdr& h = messages[i].msg_hdr;
            h.msg_name = &sources[i];
            h.msg_namelen = sizeof(sockaddr_in);
            h.msg_iov = &vectors[i];
            h.msg_iovlen = 1;
            h.msg_control = control[i].data();
            h.msg_controllen = control_size;
        }
    }
};

UdpSocket::UdpSocket(int fd, Endpoint local)
    : fd_(fd), local_(local), batch_(std::make_unique<Batch>()) {}

UdpSocket::UdpSocket(UdpSocket&& other) noexcept
    : fd_(std::exchange(other.fd_, -1)),
      local_(other.local_),
      truncated_(other.truncated_),
      batch_(std::move(other.batch_)) {}

UdpSocket& UdpSocket::operator=(UdpSocket&& other) noexcept {
    if (this != &other) {
        if (fd_ >= 0) {
            close(fd_);
        }
        fd_ = std::exchange(other.fd_, -1);
        local_ = other.local_;
        truncated_ = other.truncated_;
        batch_ = std::move(other.batch_);
    }
    return *this;
}

UdpSocket::~UdpSocket() {
    if (fd_ >= 0) {
        close(fd_);
    }
}

WakeId UdpSocket::wake_id() const noexcept { return WakeId{static_cast<std::uint64_t>(fd_)}; }

Endpoint UdpSocket::local() const noexcept { return local_; }

std::uint64_t UdpSocket::truncated() const noexcept { return truncated_; }

// The kernel's own count, exact and current; reading it costs nothing on the receive path.
std::expected<std::uint64_t, Error> UdpSocket::dropped() const noexcept {
    std::array<std::uint32_t, SK_MEMINFO_VARS> info{};
    socklen_t size = sizeof info;
    if (getsockopt(fd_, SOL_SOCKET, SO_MEMINFO, info.data(), &size) != 0) {
        return std::unexpected(error_from_errno(errno, Error::Operation::receive));
    }
    return info[SK_MEMINFO_DROPS];
}

std::expected<std::size_t, Error> UdpSocket::receive_batch(std::span<Datagram> slots) noexcept {
    const std::size_t n = std::min(slots.size(), max_batch);
    if (n == 0) {
        return 0;
    }
    Batch& b = *batch_;
    // Plain stores: cheaper than comparing first (empty poll 351 to 325 ns).
    for (std::size_t i = 0; i < n; ++i) {
        b.vectors[i] = iovec{slots[i].buffer.data(), slots[i].buffer.size()};
    }
    const int got = without_late_report(
        [&] { return recvmmsg(fd_, b.messages.data(), static_cast<unsigned>(n), MSG_DONTWAIT, nullptr); });
    if (got < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            return 0;
        }
        return std::unexpected(error_from_errno(errno, Error::Operation::receive));
    }
    // A datagram arrives whole or not at all: one the kernel cut short is dropped and counted.
    std::size_t whole = 0;
    for (std::size_t i = 0; i < static_cast<std::size_t>(got); ++i) {
        msghdr& h = b.messages[i].msg_hdr;
        const bool cut = (h.msg_flags & MSG_TRUNC) != 0;
        if (!cut) {
            slots[i].size = b.messages[i].msg_len;
            slots[i].kernel_time = timestamp_of(h);
            slots[i].source =
                Endpoint{ntohl(b.sources[i].sin_addr.s_addr), ntohs(b.sources[i].sin_port)};
        }
        // The kernel shortened these to what it wrote; the next call needs the full sizes.
        h.msg_namelen = sizeof(sockaddr_in);
        h.msg_controllen = control_size;
        h.msg_flags = 0;
        if (cut) {
            ++truncated_;
            continue;
        }
        if (whole != i) {
            std::swap(slots[whole], slots[i]);
        }
        ++whole;
    }
    return whole;
}

std::expected<bool, Error> UdpSocket::send(Endpoint to, std::span<const std::byte> bytes) noexcept {
    const sockaddr_in address = to_address(to);
    return send_result(without_late_report([&] {
        return sendto(fd_, bytes.data(), bytes.size(), MSG_DONTWAIT,
                      reinterpret_cast<const sockaddr*>(&address), sizeof address);
    }));
}

std::expected<void, Error> UdpSocket::connect(Endpoint peer) noexcept {
    const sockaddr_in address = to_address(peer);
    if (::connect(fd_, reinterpret_cast<const sockaddr*>(&address), sizeof address) != 0) {
        return std::unexpected(error_from_errno(errno, Error::Operation::connect));
    }
    return {};
}

std::expected<bool, Error> UdpSocket::send(std::span<const std::byte> bytes) noexcept {
    return send_result(
        without_late_report([&] { return ::send(fd_, bytes.data(), bytes.size(), MSG_DONTWAIT); }));
}

}  // namespace darkstar::platform
