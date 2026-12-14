#include "darkstar/platform/File.h"

#include "ErrorFromErrno.h"
#include "FileShared.h"

#include <algorithm>
#include <cerrno>
#include <unistd.h>
#include <utility>

namespace darkstar::platform {

namespace {

int sync_retrying(int (*sync)(int), int fd) noexcept {
    int rc = 0;
    do {
        rc = sync(fd);
    } while (rc < 0 && errno == EINTR);
    return rc;
}

}  // namespace

void run_flush_helper(File::Shared& shared) {
    std::int32_t seen = 0;
    std::uint64_t covered = 0;
    for (;;) {
        shared.requests.wait(seen, std::memory_order_acquire);
        seen = shared.requests.load(std::memory_order_acquire);
        if (shared.stopping.load(std::memory_order_relaxed)) {
            return;
        }
        // Requests that came while the last sync ran are covered by this one.
        const std::uint64_t want =
            std::max(covered, shared.requested_length.load(std::memory_order_acquire));
        int rc = sync_retrying(fdatasync, shared.fd);
        // fdatasync alone does not make a directory entry durable (fsync(2)), and this handle cannot
        // know whether whoever created the file ever synced it, so its first sync covers both.
        if (rc == 0 && shared.directory_fd >= 0) {
            rc = sync_retrying(fsync, shared.directory_fd);
            if (rc == 0) {
                close(shared.directory_fd);
                shared.directory_fd = -1;
            }
        }
        if (rc != 0) {
            shared.error = error_from_errno(errno, Error::Operation::flush);
            shared.durable_word.store(covered | failed_bit, std::memory_order_release);
            return;
        }
        covered = want;
        shared.durable_word.store(covered, std::memory_order_release);
    }
}

File::File(std::unique_ptr<Shared> shared, std::uint64_t size_at_open) noexcept
    : shared_(std::move(shared)), fd_(shared_->fd), appended_(size_at_open) {}

// The moved-from File keeps no descriptor, so a mistaken use of it fails instead of writing into
// the file the new owner holds.
File::File(File&& other) noexcept
    : shared_(std::move(other.shared_)),
      fd_(std::exchange(other.fd_, -1)),
      appended_(std::exchange(other.appended_, 0)),
      failure_(std::exchange(other.failure_, std::nullopt)) {}

File& File::operator=(File&& other) noexcept {
    if (this != &other) {
        shared_ = std::move(other.shared_);
        fd_ = std::exchange(other.fd_, -1);
        appended_ = std::exchange(other.appended_, 0);
        failure_ = std::exchange(other.failure_, std::nullopt);
    }
    return *this;
}
File::~File() = default;

std::expected<void, Error> File::append(std::span<const std::byte> bytes) noexcept {
    if (failure_) {
        return std::unexpected(*failure_);
    }
    std::size_t done = 0;
    while (done < bytes.size()) {
        const ssize_t n = write(fd_, bytes.data() + done, bytes.size() - done);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            failure_ = error_from_errno(errno, Error::Operation::append);
            return std::unexpected(*failure_);
        }
        done += static_cast<std::size_t>(n);
    }
    appended_ += bytes.size();
    return {};
}

std::uint64_t File::appended() const noexcept { return appended_; }

void File::start_flush() noexcept {
    if (!shared_) {
        return;  // moved from
    }
    // Release: a helper that reads this length, even ahead of its request, sees the writes before it.
    shared_->requested_length.store(appended_, std::memory_order_release);
    shared_->requests.fetch_add(1, std::memory_order_release);  // publishes the length with it
    shared_->requests.notify_one();
}

std::expected<std::uint64_t, Error> File::durable() const noexcept {
    if (!shared_) {
        return std::unexpected(Error{Error::Kind::closed, Error::Operation::flush, EBADF});
    }
    const std::uint64_t word = shared_->durable_word.load(std::memory_order_acquire);
    if ((word & failed_bit) != 0) {
        return std::unexpected(shared_->error);
    }
    return word;
}

std::expected<std::size_t, Error> File::read(std::uint64_t offset,
                                             std::span<std::byte> out) const noexcept {
    std::size_t done = 0;
    while (done < out.size()) {
        const ssize_t n = pread(fd_, out.data() + done, out.size() - done,
                                static_cast<off_t>(offset + done));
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
