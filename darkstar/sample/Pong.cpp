#include "darkstar/sample/Pong.h"

#include "darkstar/platform/Machine.h"
#include "darkstar/platform/Program.h"
#include "darkstar/platform/Runner.h"

#include <limits>
#include <utility>

namespace darkstar::sample {
namespace {

constexpr int receive_failed = 3;

} // namespace

Pong::Pong(platform::Program& program, platform::UdpSocket socket)
    : program_(program), socket_(std::move(socket)) {
    for (std::size_t i = 0; i < batch; ++i) {
        slots_[i].buffer = storage_[i];
    }
}

platform::StepResult Pong::step() {
    const auto received = socket_.receive_batch(slots_);
    if (!received) {
        program_.stop(receive_failed);
        return {.kind = platform::StepResult::Kind::idle, .wake = 0};
    }
    for (std::size_t i = 0; i < *received; ++i) {
        const platform::Datagram& datagram = slots_[i];
        if (datagram.size != ping_bytes) {
            continue;
        }
        // A send fails for one sender alone (a full queue, a source port of 0): lose that answer, keep going.
        (void)socket_.send(datagram.source, datagram.buffer.first(datagram.size));
    }
    // A full batch may have left more waiting. Otherwise sleep until a ping wakes pong, with no polling.
    if (*received == batch) {
        return {.kind = platform::StepResult::Kind::worked, .wake = 0};
    }
    return {.kind = platform::StepResult::Kind::wake_at, .wake = std::numeric_limits<platform::Ticks>::max()};
}

std::expected<void, platform::Error> assemble_pong(platform::Machine& machine, platform::Runner& runner,
                                                   const PongConfig& config) {
    auto socket = machine.udp(config.local);
    if (!socket) {
        return std::unexpected(socket.error());
    }
    const platform::WakeId wake = socket->wake_id();
    auto& pong = runner.emplace<Pong>(platform::Placement::off_path, config.core, runner.program(),
                                      std::move(*socket));
    runner.wake_on(pong, wake);
    return {};
}

} // namespace darkstar::sample
