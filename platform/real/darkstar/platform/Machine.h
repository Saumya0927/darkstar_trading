#pragma once

#include "darkstar/platform/Clock.h"
#include "darkstar/platform/CorePlan.h"
#include "darkstar/platform/Endpoint.h"
#include "darkstar/platform/Error.h"
#include "darkstar/platform/File.h"
#include "darkstar/platform/InputFile.h"
#include "darkstar/platform/Memory.h"
#include "darkstar/platform/UdpSocket.h"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <string_view>

namespace darkstar::platform {

// The host. Components receive their handles from it when they are created.
class Machine {
public:
    explicit Machine(CorePlan plan);

    Clock& clock() noexcept { return clock_; }
    [[nodiscard]] const CorePlan& plan() const noexcept { return plan_; }
    [[nodiscard]] std::expected<UdpSocket, Error> udp(Endpoint local);  // port 0 picks a free port
    // Creates the file if missing and starts its flush helper on the off path cores.
    // A failed open leaves an existing file as it was.
    [[nodiscard]] std::expected<File, Error> open_file(std::string_view path, bool truncate);
    // For a regular file that exists, and never creates one
    [[nodiscard]] std::expected<InputFile, Error> open_input(std::string_view path) const;
    // For startup, since it waits for every page. Throws std::bad_alloc when there is too little
    [[nodiscard]] Memory memory(std::size_t bytes) const;
    [[nodiscard]] std::expected<std::uint64_t, Error> free_disk_bytes(std::string_view path) const;

private:
    CorePlan plan_;
    Clock clock_;
};

}  // namespace darkstar::platform
