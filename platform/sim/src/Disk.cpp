// The simulated disk. Appends are readable at once, and each file's flushes complete in order
// after times drawn from measured small durable writes.
#include "darkstar/platform/File.h"
#include "darkstar/platform/Random.h"
#include "darkstar/platform/Tables.h"
#include "darkstar/platform/internal/WorldState.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <string>
#include <utility>

namespace darkstar::platform {

namespace detail {

void FileBytes::append(std::span<const std::byte> bytes) {
    while (!bytes.empty()) {
        const auto at = static_cast<std::size_t>(size_ % chunk);
        if (at == 0) {
            chunks_.push_back(std::make_unique_for_overwrite<std::byte[]>(chunk));
        }
        const std::size_t n = std::min(chunk - at, bytes.size());
        std::memcpy(chunks_.back().get() + at, bytes.data(), n);
        size_ += n;
        bytes = bytes.subspan(n);
    }
}

std::size_t FileBytes::read(std::uint64_t offset, std::span<std::byte> out) const noexcept {
    std::size_t done = 0;
    while (done < out.size() && offset < size_) {
        const auto at = static_cast<std::size_t>(offset % chunk);
        const std::size_t n = std::min({chunk - at, out.size() - done, static_cast<std::size_t>(size_ - offset)});
        std::memcpy(out.data() + done, chunks_[static_cast<std::size_t>(offset / chunk)].get() + at, n);
        done += n;
        offset += n;
    }
    return done;
}

std::expected<std::pair<std::uint64_t, std::uint64_t>, Error> WorldState::open(
    std::uint32_t machine, std::string_view path, bool truncate) {
    seam_call(0);
    DiskState& disk = disks[machine];
    DiskFile& file = disk.files[std::string(path)];
    if (truncate) {
        disk.used -= file.bytes.size();
        file.bytes.clear();
    }
    // Flush draws are keyed by the file's name, so other files' flushes never shift them.
    const std::string key = machines[machine].name + "/" + std::string(path);
    const std::uint64_t entity = hash_bytes(std::as_bytes(std::span<const char>(key)));
    const std::uint64_t id = next_handle++;
    file_handles.emplace(id, FileHandleState{machine, &file, entity});
    return std::pair{id, std::uint64_t{file.bytes.size()}};
}

std::expected<void, Error> WorldState::append(std::uint64_t handle, std::span<const std::byte> bytes) {
    seam_call(0);
    const FileHandleState& h = entry(file_handles, handle);
    DiskState& disk = disks[h.machine];
    if (bytes.size() > disk.capacity - disk.used) {
        return std::unexpected(Error{Error::Kind::disk_full, Error::Operation::append, 0});
    }
    DiskFile& file = *h.file;
    file.bytes.append(bytes);
    disk.used += bytes.size();
    emit_seam(EventKind::append, h.machine, static_cast<std::uint32_t>(handle), bytes);
    return {};
}

void WorldState::start_flush(std::uint64_t handle, std::uint64_t covers) {
    seam_call(0);
    const FileHandleState& h = entry(file_handles, handle);
    DiskFile& file = *h.file;
    const std::int64_t start = local_time(h.machine);
    const std::int64_t takes =
        quantile(flush_ns(), to_ppb(draw(config.seed, Stream::disk, h.flush_entity, file.flushes++)));
    const std::int64_t done = std::max(start + takes, file.last_flush_done);
    file.last_flush_done = done;
    const auto channel = static_cast<std::uint32_t>(handle);
    emit_seam(EventKind::flush_start, h.machine, channel, {});
    schedule(Timed{done, 0, Timed::Kind::flush_done, h.machine, {}, {}, handle, covers, {}});
}

void WorldState::complete_flush(const Timed& timed) {
    const std::uint64_t covers = timed.value;
    const auto found = file_handles.find(timed.handle);
    if (found != file_handles.end()) {
        found->second.durable = std::max(found->second.durable, covers);
    }
    std::array<std::byte, sizeof covers> length{};
    std::memcpy(length.data(), &covers, sizeof covers);
    emit(EventKind::flush_done, timed.machine, none, none, static_cast<std::uint32_t>(timed.handle),
         length, now_ns);
}

std::uint64_t WorldState::durable(std::uint64_t handle) const { return entry(file_handles, handle).durable; }

std::size_t WorldState::read(std::uint64_t handle, std::uint64_t offset, std::span<std::byte> out) const {
    return entry(file_handles, handle).file->bytes.read(offset, out);
}

std::uint64_t WorldState::free_space(std::uint32_t machine) const {
    return disks[machine].capacity - disks[machine].used;
}

void WorldState::close_file(std::uint64_t handle) noexcept { file_handles.erase(handle); }

}  // namespace detail

std::expected<File, Error> Machine::open_file(std::string_view path, bool truncate) {
    auto opened = world_->open(index_, path, truncate);
    if (!opened) {
        return std::unexpected(opened.error());
    }
    return File(*world_, opened->first, opened->second);
}

std::expected<std::uint64_t, Error> Machine::free_disk_bytes(std::string_view) const {
    world_->seam_call(0);
    return world_->free_space(index_);
}

File::File(File&& other) noexcept
    : world_(other.world_),
      id_(std::exchange(other.id_, 0)),
      appended_(other.appended_),
      failure_(other.failure_) {}

File& File::operator=(File&& other) noexcept {
    if (this != &other) {
        if (id_ != 0) {
            world_->close_file(id_);
        }
        world_ = other.world_;
        id_ = std::exchange(other.id_, 0);
        appended_ = other.appended_;
        failure_ = other.failure_;
    }
    return *this;
}

File::~File() {
    if (id_ != 0) {
        world_->close_file(id_);
    }
}

std::expected<void, Error> File::append(std::span<const std::byte> bytes) noexcept {
    if (failure_) {
        return std::unexpected(*failure_);
    }
    auto done = world_->append(id_, bytes);
    if (!done) {
        failure_ = done.error();
        return std::unexpected(*failure_);
    }
    appended_ += bytes.size();
    return {};
}

std::uint64_t File::appended() const noexcept { return appended_; }

void File::start_flush() noexcept { world_->start_flush(id_, appended_); }

std::expected<std::uint64_t, Error> File::durable() const noexcept {
    world_->seam_call(0);
    return world_->durable(id_);
}

std::expected<std::size_t, Error> File::read(std::uint64_t offset, std::span<std::byte> out) const noexcept {
    world_->seam_call(0);
    return world_->read(id_, offset, out);
}

std::expected<InputFile, Error> Machine::open_input(std::string_view path) const {
    world_->seam_call(0);
    const auto& files = world_->disks[index_].files;
    const auto found = files.find(std::string(path));
    if (found == files.end()) {
        return std::unexpected(Error{Error::Kind::not_found, Error::Operation::open, 0});
    }
    return InputFile(*world_, found->second);
}

InputFile::InputFile(detail::WorldState& world, const detail::DiskFile& file) noexcept
    : world_(&world), file_(&file), size_(file.bytes.size()) {}

InputFile::InputFile(InputFile&& other) noexcept
    : world_(other.world_),
      file_(std::exchange(other.file_, nullptr)),
      size_(std::exchange(other.size_, 0)) {}

InputFile& InputFile::operator=(InputFile&& other) noexcept {
    world_ = other.world_;
    file_ = std::exchange(other.file_, nullptr);
    size_ = std::exchange(other.size_, 0);
    return *this;
}

std::expected<std::size_t, Error> InputFile::read(std::uint64_t offset,
                                                  std::span<std::byte> out) const noexcept {
    DARKSTAR_ASSERT(file_ != nullptr && "read from an InputFile that was moved from");
    world_->seam_call(0);
    return file_->bytes.read(offset, out);
}

void World::put_file(const Machine& machine, std::string_view path,
                     std::span<const std::byte> bytes) {
    DARKSTAR_ASSERT(!state_->started && "put_file is for before the run");
    detail::DiskState& disk = state_->disks[machine.index_];
    detail::DiskFile& file = disk.files[std::string(path)];
    disk.used -= file.bytes.size();
    file.bytes.clear();
    DARKSTAR_ASSERT(bytes.size() <= disk.capacity - disk.used);
    file.bytes.append(bytes);
    disk.used += bytes.size();
}

std::vector<std::byte> World::file(const Machine& machine, std::string_view path) const {
    const auto& files = state_->disks[machine.index_].files;
    const auto found = files.find(std::string(path));
    if (found == files.end()) {
        return {};
    }
    std::vector<std::byte> out(static_cast<std::size_t>(found->second.bytes.size()));
    found->second.bytes.read(0, out);
    return out;
}

}  // namespace darkstar::platform
