#include "darkstar/platform/Machine.h"

#include "ErrorFromErrno.h"
#include "FileShared.h"

#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netinet/in.h>
#include <new>
#include <pthread.h>
#include <sched.h>
#include <string>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <system_error>
#include <thread>
#include <unistd.h>

namespace darkstar::platform {

Machine::Machine(CorePlan plan)
    : plan_(std::move(plan)), clock_(measured_ticks_per_second()) {}

std::expected<UdpSocket, Error> Machine::udp(Endpoint local) {
    const int fd = socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0) {
        return std::unexpected(error_from_errno(errno, Error::Operation::bind));
    }
    const int on = 1;
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(local.port);
    address.sin_addr.s_addr = htonl(local.address);
    socklen_t length = sizeof address;
    if (setsockopt(fd, SOL_SOCKET, SO_TIMESTAMPNS, &on, sizeof on) != 0 ||
        bind(fd, reinterpret_cast<const sockaddr*>(&address), sizeof address) != 0 ||
        getsockname(fd, reinterpret_cast<sockaddr*>(&address), &length) != 0) {
        const int code = errno;
        close(fd);
        return std::unexpected(error_from_errno(code, Error::Operation::bind));
    }
    return UdpSocket(fd, Endpoint{ntohl(address.sin_addr.s_addr), ntohs(address.sin_port)});
}

// Every step that can fail comes before the first change to the file system that would need
// undoing, except creating the file, which a failure undoes; the truncation comes last of all, so a
// failed open leaves an existing file as it was.
std::expected<File, Error> Machine::open_file(std::string_view path, bool truncate) {
    cpu_set_t cores;
    CPU_ZERO(&cores);
    for (const int core : plan_.off_path) {
        if (core < 0 || core >= CPU_SETSIZE) {
            return std::unexpected(Error{Error::Kind::invalid, Error::Operation::open, EINVAL});
        }
        CPU_SET(static_cast<std::size_t>(core), &cores);
    }
    // Allocated before anything is opened, so running out of memory leaves nothing behind.
    const std::string name(path);
    const std::size_t slash = name.find_last_of('/');
    const std::string parent = slash == std::string::npos ? "." : name.substr(0, slash + 1);
    auto shared = std::make_unique<File::Shared>();
    // O_EXCL first, so the platform knows whether it created the file.
    int fd = open(name.c_str(), O_RDWR | O_APPEND | O_CLOEXEC | O_CREAT | O_EXCL, 0644);
    const bool created = fd >= 0;
    if (fd < 0 && errno == EEXIST) {
        fd = open(name.c_str(), O_RDWR | O_APPEND | O_CLOEXEC);
    }
    if (fd < 0) {
        return std::unexpected(error_from_errno(errno, Error::Operation::open));
    }
    shared->fd = fd;  // closed by Shared from here on, on every path
    const auto fail = [&](int code) -> std::unexpected<Error> {
        if (created) {
            unlink(name.c_str());
        }
        return std::unexpected(error_from_errno(code, Error::Operation::open));
    };
    shared->directory_fd = open(parent.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (shared->directory_fd < 0) {
        return fail(errno);
    }
    try {
        shared->helper = std::thread(run_flush_helper, std::ref(*shared));
    } catch (const std::system_error& e) {
        return fail(e.code().value());
    } catch (const std::bad_alloc&) {
        return fail(ENOMEM);
    }
    if (!plan_.off_path.empty()) {
        const int rc = pthread_setaffinity_np(shared->helper.native_handle(), sizeof cores, &cores);
        if (rc != 0) {
            return fail(rc);
        }
    }
    if (truncate && !created && ftruncate(fd, 0) != 0) {
        return fail(errno);
    }
    struct stat st {};
    if (fstat(fd, &st) != 0) {
        return fail(errno);
    }
    return File(std::move(shared), static_cast<std::uint64_t>(st.st_size));
}

std::expected<std::uint64_t, Error> Machine::free_disk_bytes(std::string_view path) const {
    const std::string name(path);
    struct statvfs fs {};
    if (statvfs(name.c_str(), &fs) != 0) {
        return std::unexpected(error_from_errno(errno, Error::Operation::free_space));
    }
    return static_cast<std::uint64_t>(fs.f_bavail) * fs.f_frsize;
}

}  // namespace darkstar::platform
