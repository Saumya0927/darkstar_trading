#include "darkstar/sample/Ping.h"

#include "darkstar/platform/Machine.h"
#include "darkstar/platform/Program.h"
#include "darkstar/platform/Runner.h"

#include <utility>

namespace darkstar::sample {
namespace {

constexpr int network_failed = 3;
constexpr int file_failed = 4;

constexpr platform::StepResult worked{.kind = platform::StepResult::Kind::worked, .wake = 0};
constexpr platform::StepResult idle{.kind = platform::StepResult::Kind::idle, .wake = 0};

platform::StepResult wake_at(platform::Ticks when) {
    return {.kind = platform::StepResult::Kind::wake_at, .wake = when};
}

} // namespace

Ping::Ping(platform::Clock& clock, platform::Program& program, platform::UdpSocket socket,
           platform::File file, std::uint64_t count)
    : clock_(clock), program_(program), socket_(std::move(socket)), file_(std::move(file)), count_(count),
      interval_(clock.ticks_per_second() / 100), last_wait_(clock.ticks_per_second() / 10) {
    for (std::size_t i = 0; i < batch; ++i) {
        slots_[i].buffer = storage_[i];
    }
}

// An answer counts once, and only while its ping's slot still holds it: the slot is reused 256
// pings later by a ping sent at a later counter, so an older answer no longer matches.
bool Ping::take(const PingMessage& answer) {
    if (answer.sequence >= sent_)
        return false;

    Sent& sent = sends_[answer.sequence % window];
    if (!sent.awaiting || sent.at != answer.sent)
        return false;

    sent.awaiting = false;
    return true;
}

bool Ping::record(const PingMessage& answer, platform::Ticks arrived) {
    const Record entry{.sequence = answer.sequence, .sent = answer.sent, .arrived = arrived};
    if (!file_.append(encode_record(entry)))
        return false;

    if (++unflushed_ == flush_every) {
        file_.start_flush();
        unflushed_ = 0;
    }
    return true;
}

platform::StepResult Ping::step() {
    // A failed flush is permanent: stop now, not after every remaining ping and the final flush.
    if (!file_.durable()) {
        program_.stop(file_failed);
        return idle;
    }
    const auto received = socket_.receive_batch(slots_);
    if (!received) {
        program_.stop(network_failed);
        return idle;
    }
    const platform::Ticks now = clock_.now();
    for (std::size_t i = 0; i < *received && !flushing_; ++i) {
        const platform::Datagram& datagram = slots_[i];
        const auto answer = decode_ping(datagram.buffer.first(datagram.size));
        if (answer && take(*answer) && !record(*answer, now)) {
            program_.stop(file_failed);
            return idle;
        }
    }
    if (*received == batch) {
        return worked;
    }

    if (sent_ < count_) {
        if (now < next_send_) {
            return wake_at(next_send_);
        }
        if (sent_ == 0) {
            first_send_ = now;
        }
        const auto queued = socket_.send(encode_ping(PingMessage{.sequence = sent_, .sent = now}));
        if (!queued) {
            program_.stop(network_failed);
            return idle;
        }
        // A full send queue (false) loses this ping; its sequence number shows as a gap in the file.
        sends_[sent_ % window] = Sent{.at = now, .awaiting = true};
        ++sent_;
        // The next beat after now: a late step skips the beats it missed rather than sending a burst.
        next_send_ = first_send_ + ((now - first_send_) / interval_ + 1) * interval_;
        if (sent_ < count_) {
            return wake_at(next_send_);
        }
        wait_until_ = now + last_wait_;
    }

    if (!flushing_) {
        if (now < wait_until_) {
            return wake_at(wait_until_);
        }
        file_.start_flush();
        flushing_ = true;
    }
    const auto durable = file_.durable();
    if (!durable) {
        program_.stop(file_failed);
        return idle;
    }
    if (*durable == file_.appended()) {
        program_.stop(0);
    }
    return idle;
}

std::expected<void, platform::Error> assemble_ping(platform::Machine& machine, platform::Runner& runner,
                                                   const PingConfig& config) {
    auto socket = machine.udp(config.local);
    if (!socket) {
        return std::unexpected(socket.error());
    }
    if (auto connected = socket->connect(config.pong); !connected) {
        return std::unexpected(connected.error());
    }
    auto file = machine.open_file(config.path, true);
    if (!file) {
        return std::unexpected(file.error());
    }
    const platform::WakeId wake = socket->wake_id();
    auto& ping = runner.emplace<Ping>(platform::Placement::off_path, config.core, machine.clock(),
                                      runner.program(), std::move(*socket), std::move(*file), config.count);
    runner.wake_on(ping, wake);
    return {};
}

} // namespace darkstar::sample
