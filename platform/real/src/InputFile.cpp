#include "darkstar/platform/InputFile.h"

#include "ErrorFromErrno.h"
#include "ReadAt.h"
#include "darkstar/platform/Machine.h"

#include <cerrno>
#include <fcntl.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>

namespace darkstar::platform {

InputFile::InputFile(InputFile&& other) noexcept
    : size_(std::exchange(other.size_, 0)), fd_(std::exchange(other.fd_, -1)) {}

// The old descriptor ends up in taken, whose destructor closes it
InputFile& InputFile::operator=(InputFile&& other) noexcept {
    InputFile taken(std::move(other));
    std::swap(size_, taken.size_);
    std::swap(fd_, taken.fd_);
    return *this;
}

InputFile::~InputFile() {
    if (fd_ >= 0) {
        close(fd_);
    }
}

std::expected<std::size_t, Error> InputFile::read(std::uint64_t offset,
                                                  std::span<std::byte> out) const noexcept {
    return read_at(fd_, offset, out);
}

std::expected<InputFile, Error> Machine::open_input(std::string_view path) const {
    const std::string name(path);
    InputFile file(open(name.c_str(), O_RDONLY | O_CLOEXEC));
    struct stat st {};
    if (file.fd_ < 0 || fstat(file.fd_, &st) != 0) {
        return std::unexpected(error_from_errno(errno, Error::Operation::open));
    }
    if (!S_ISREG(st.st_mode)) {
        return std::unexpected(Error{Error::Kind::invalid, Error::Operation::open, EINVAL});
    }
    file.size_ = static_cast<std::uint64_t>(st.st_size);
    return file;
}

}  // namespace darkstar::platform
