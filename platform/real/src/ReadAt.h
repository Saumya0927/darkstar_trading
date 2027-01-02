#pragma once

#include "ErrorFromErrno.h"
#include "darkstar/platform/Error.h"

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <unistd.h>

namespace darkstar::platform {

// pread may return early, so this asks again until out is full or the file ends
inline std::expected<std::size_t, Error> read_at(int fd, std::uint64_t offset,
                                                 std::span<std::byte> out) noexcept {
    std::size_t done = 0;
    while (done < out.size()) {
        const ssize_t n =
            pread(fd, out.data() + done, out.size() - done, static_cast<off_t>(offset + done));
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return std::unexpected(error_from_errno(errno, Error::Operation::read));
        }
        if (n == 0) {
            break;
        }
        done += static_cast<std::size_t>(n);
    }
    return done;
}

}  // namespace darkstar::platform
