#include "darkstar/sample/SystemCallFaults.h"

#include <sys/socket.h>
#include <sys/types.h>

#include <atomic>
#include <cerrno>
#include <ctime>

// The linker's --wrap names these; they cannot be renamed.
extern "C" int __real_fdatasync(int fd);                                                      // NOLINT(bugprone-reserved-identifier)
extern "C" int __real_recvmmsg(int fd, mmsghdr* messages, unsigned int count, int flags, timespec* timeout);  // NOLINT(bugprone-reserved-identifier)
extern "C" ssize_t __real_send(int fd, const void* bytes, size_t size, int flags);           // NOLINT(bugprone-reserved-identifier)
extern "C" ssize_t __real_sendto(int fd, const void* bytes, size_t size, int flags,          // NOLINT(bugprone-reserved-identifier)
                                 const sockaddr* to, socklen_t length);

namespace {

bool take(std::atomic<int>& count) {
    int left = count.load();
    while (left > 0) {
        if (count.compare_exchange_weak(left, left - 1)) {
            return true;
        }
    }
    return false;
}

}  // namespace

extern "C" int __wrap_fdatasync(int fd) {  // NOLINT(bugprone-reserved-identifier)
    if (take(darkstar::sample::faults::fdatasync_failures)) {
        errno = EIO;
        return -1;
    }
    return __real_fdatasync(fd);
}

extern "C" int __wrap_recvmmsg(int fd, mmsghdr* messages, unsigned int count, int flags,  // NOLINT(bugprone-reserved-identifier)
                               timespec* timeout) {
    if (take(darkstar::sample::faults::recvmmsg_failures)) {
        errno = ENOMEM;
        return -1;
    }
    return __real_recvmmsg(fd, messages, count, flags, timeout);
}

extern "C" ssize_t __wrap_send(int fd, const void* bytes, size_t size, int flags) {  // NOLINT(bugprone-reserved-identifier)
    if (take(darkstar::sample::faults::send_failures)) {
        errno = EPERM;
        return -1;
    }
    return __real_send(fd, bytes, size, flags);
}

extern "C" ssize_t __wrap_sendto(int fd, const void* bytes, size_t size, int flags,  // NOLINT(bugprone-reserved-identifier)
                                 const sockaddr* to, socklen_t length) {
    if (take(darkstar::sample::faults::sendto_failures)) {
        errno = EPERM;
        return -1;
    }
    return __real_sendto(fd, bytes, size, flags, to, length);
}
