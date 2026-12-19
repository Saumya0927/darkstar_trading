// The simulated network: links, receive buffers, deliveries, and the UdpSocket handle.
#include "darkstar/platform/Random.h"
#include "darkstar/platform/Tables.h"
#include "darkstar/platform/UdpSocket.h"
#include "darkstar/platform/internal/WorldState.h"

#include <algorithm>
#include <utility>

namespace darkstar::platform {

namespace detail {

namespace {

constexpr std::uint64_t receive_buffer = 212'992;  // net.core.rmem_default
// Kernel overhead per datagram, fitted to the default buffer on an 8 core Xeon Platinum 8260 VM.
constexpr std::uint64_t per_datagram_charge = 900;
constexpr std::int64_t self_link_ns = 5'000;
constexpr std::size_t largest_datagram = 65'507;  // UDP over IPv4
// Seam call costs measured over loopback on an 8 core Xeon Platinum 8260 VM.
constexpr std::int64_t send_cost_ns = 3'100;
constexpr std::int64_t connected_send_cost_ns = send_cost_ns - 247;  // skips the route lookup
constexpr std::int64_t single_receive_ns = 1'030;
constexpr std::int64_t batched_receive_ns = 410;
constexpr std::uint16_t first_ephemeral_port = 32'768;  // net.ipv4.ip_local_port_range
constexpr std::uint16_t last_ephemeral_port = 60'999;

// Why a datagram was dropped, in a drop event's channel.
constexpr std::uint32_t dropped_on_link = 1;
constexpr std::uint32_t dropped_no_socket = 2;
constexpr std::uint32_t dropped_buffer_full = 3;

std::uint64_t pair_entity(std::uint32_t from, std::uint32_t to) {
    return (std::uint64_t{from} << 16) | to;
}

}  // namespace

std::expected<std::uint64_t, Error> WorldState::bind(std::uint32_t machine, Endpoint local) {
    seam_call(0);
    const std::uint32_t own = machines[machine].address;
    if (local.address != 0 && local.address != own) {
        return std::unexpected(Error{Error::Kind::invalid, Error::Operation::bind, 0});
    }
    const auto taken = [&](std::uint16_t port) { return ports.contains({machine, port}); };
    const auto advance = [](std::uint16_t port) {
        return port == last_ephemeral_port ? first_ephemeral_port : static_cast<std::uint16_t>(port + 1);
    };
    std::uint16_t port = local.port;
    if (port == 0) {
        std::uint16_t& next = machines[machine].next_port;
        std::uint32_t tried = 0;
        while (taken(next) && tried++ <= last_ephemeral_port - first_ephemeral_port) {
            next = advance(next);
        }
        if (taken(next)) {
            return std::unexpected(Error{Error::Kind::address_in_use, Error::Operation::bind, 0});
        }
        port = next;
        next = advance(next);
    } else if (taken(port)) {
        return std::unexpected(Error{Error::Kind::address_in_use, Error::Operation::bind, 0});
    }
    const std::uint64_t id = next_handle++;
    sockets.emplace(id, SocketState{.machine = machine, .local = Endpoint{own, port}});
    ports.emplace(std::pair{machine, port}, id);
    return id;
}

void WorldState::close_socket(std::uint64_t id) noexcept {
    const auto found = sockets.find(id);
    if (found != sockets.end()) {
        ports.erase({found->second.machine, found->second.local.port});
        sockets.erase(found);
    }
}

void WorldState::set_link(std::uint32_t from, std::uint32_t to, const LinkSettings& settings) {
    DARKSTAR_ASSERT(!started && "set the link before the run");
    DARKSTAR_ASSERT(settings.delay_ns >= 0 && settings.jitter_ns >= 0 &&
                    settings.loss_ppm <= 1'000'000 && settings.duplicate_ppm <= 1'000'000 &&
                    "link settings out of range");
    links[{from, to}] = LinkState{settings};
}

// A link no test set draws its settings from the seed when it first carries a datagram.
LinkState& WorldState::link(std::uint32_t from, std::uint32_t to) {
    const auto found = links.find({from, to});
    if (found != links.end()) {
        return found->second;
    }
    LinkSettings s{self_link_ns, 0, 0, 0};
    if (from != to) {
        const std::uint64_t e = pair_entity(from, to);
        const std::uint64_t seed = config.seed;
        s.delay_ns = quantile(link_delay_ns(), to_ppb(draw(seed, Stream::link, e, 0)));
        s.jitter_ns = s.delay_ns / 4;
        s.loss_ppm = below(draw(seed, Stream::link, e, 1), 2) == 0
                         ? 0
                         : static_cast<std::uint32_t>(1 + below(draw(seed, Stream::link, e, 2), 1000));
        s.duplicate_ppm = below(draw(seed, Stream::link, e, 3), 2) == 0
                              ? 0
                              : static_cast<std::uint32_t>(1 + below(draw(seed, Stream::link, e, 4), 10'000));
    }
    return links.emplace(std::pair{from, to}, LinkState{s}).first->second;
}

std::expected<bool, Error> WorldState::send(std::uint64_t socket, Endpoint to,
                                            std::span<const std::byte> bytes) {
    return send_from(socket, to, bytes, send_cost_ns);
}

void WorldState::connect(std::uint64_t socket, Endpoint peer) noexcept {
    seam_call(0);
    entry(sockets, socket).peer = peer;
}

std::expected<bool, Error> WorldState::send_to_peer(std::uint64_t socket, std::span<const std::byte> bytes) {
    const std::optional<Endpoint> peer = entry(sockets, socket).peer;
    if (!peer) {
        seam_call(0);
        return std::unexpected(Error{Error::Kind::invalid, Error::Operation::send, 0});
    }
    return send_from(socket, *peer, bytes, connected_send_cost_ns);
}

std::expected<bool, Error> WorldState::send_from(std::uint64_t socket, Endpoint to,
                                                 std::span<const std::byte> bytes, std::int64_t cost_ns) {
    const SocketState& from = entry(sockets, socket);
    const std::uint32_t machine = from.machine;
    if (bytes.size() > largest_datagram) {
        return std::unexpected(Error{Error::Kind::invalid, Error::Operation::send, 0});
    }
    const Endpoint source = from.local;
    const std::int64_t departure = local_time(machine);
    // Hashed once here and carried by the delivery and the receive.
    const std::uint64_t hash = bytes.empty() ? 0 : hash_bytes(bytes);
    emit_seam(EventKind::send, machine, to.port, bytes, hash);
    seam_call(cost_ns);
    // Machine N has address 10.0.0.N+1
    const std::uint32_t dest = to.address - machines.front().address;
    if (to.address < machines.front().address || dest >= machines.size()) {
        emit(EventKind::drop, machine, none, none, dropped_no_socket, bytes, departure, hash);
        return true;
    }
    LinkState& l = link(machine, dest);
    const std::uint64_t k = l.sent++;
    const std::uint64_t e = pair_entity(machine, dest) | (1ULL << 40);
    const std::uint64_t seed = config.seed;
    if (below(draw(seed, Stream::link, e, 3 * k), 1'000'000) < l.settings.loss_ppm) {
        emit(EventKind::drop, dest, none, none, dropped_on_link, bytes, departure, hash);
        return true;
    }
    const int copies = below(draw(seed, Stream::link, e, 3 * k + 1), 1'000'000) < l.settings.duplicate_ppm ? 2 : 1;
    for (int copy = 0; copy < copies; ++copy) {
        const auto jitter_bound = static_cast<std::uint64_t>(l.settings.jitter_ns) + 1;
        const auto jitter = static_cast<std::int64_t>(
            below(draw(seed, Stream::link, e | (std::uint64_t(copy) << 41), 3 * k + 2), jitter_bound));
        schedule(Timed{departure + l.settings.delay_ns + jitter, 0, Timed::Kind::deliver, dest, to,
                       source, 0, hash, take_payload(bytes)});
    }
    return true;
}

void WorldState::deliver(Timed& timed) {
    const std::uint32_t machine = timed.machine;
    const std::uint64_t hash = timed.value;
    std::vector<std::byte>& bytes = timed.payload;
    const auto port = ports.find({machine, timed.to.port});
    if (port == ports.end()) {
        emit(EventKind::drop, machine, none, none, dropped_no_socket, bytes, now_ns, hash);
        give_payload(std::move(bytes));
        return;
    }
    const auto found = sockets.find(port->second);
    SocketState& s = found->second;
    if (s.peer && *s.peer != timed.source) {
        // A connected socket matches only its peer, so the kernel finds no socket for this one.
        emit(EventKind::drop, machine, none, none, dropped_no_socket, bytes, now_ns, hash);
        give_payload(std::move(bytes));
        return;
    }
    // The kernel charges each datagram its buffer overhead, not only its payload.
    const std::uint64_t charge = per_datagram_charge + bytes.size();
    if (s.charged + charge > receive_buffer) {
        ++s.dropped;
        emit(EventKind::drop, machine, none, none, dropped_buffer_full, bytes, now_ns, hash);
        give_payload(std::move(bytes));
        return;
    }
    s.charged += charge;
    emit(EventKind::delivery, machine, none, none, static_cast<std::uint32_t>(found->first), bytes,
         now_ns, hash);
    s.queue.push_back(
        Queued{std::move(bytes), timed.source, machines[machine].clock.kernel_time_at(now_ns), hash});
    for (const std::uint32_t waiter : s.waiters) {
        ComponentState& c = components[waiter];
        c.ready_ns = std::min(c.ready_ns, now_ns);
        if (!index_dirty_) {
            refresh(waiter);
        }
    }
}

std::size_t WorldState::receive(std::uint64_t socket, std::span<Datagram> slots) {
    SocketState& s = entry(sockets, socket);
    const std::size_t n = std::min(slots.size(), s.queue.size());
    seam_call(n == 0 ? 0 : n == 1 ? single_receive_ns : static_cast<std::int64_t>(n) * batched_receive_ns);
    std::size_t whole = 0;
    for (std::size_t i = 0; i < n; ++i) {
        Queued q = std::move(s.queue.front());
        s.queue.pop_front();
        s.charged -= per_datagram_charge + q.bytes.size();
        emit_seam(EventKind::receive, s.machine, static_cast<std::uint32_t>(socket), q.bytes, q.hash);
        if (q.bytes.size() > slots[whole].buffer.size()) {
            ++s.too_big;
            give_payload(std::move(q.bytes));
            continue;
        }
        Datagram& d = slots[whole++];
        std::copy(q.bytes.begin(), q.bytes.end(), d.buffer.begin());
        d.size = static_cast<std::uint32_t>(q.bytes.size());
        d.kernel_time = q.kernel_time;
        d.source = q.source;
        give_payload(std::move(q.bytes));
    }
    return whole;
}

// Buffers are reused so a steady flow allocates nothing. give_payload caps the pool near 8 MiB.
std::vector<std::byte> WorldState::take_payload(std::span<const std::byte> bytes) {
    if (spare_payloads_.empty()) {
        return {bytes.begin(), bytes.end()};
    }
    std::vector<std::byte> out = std::move(spare_payloads_.back());
    spare_payloads_.pop_back();
    out.assign(bytes.begin(), bytes.end());
    return out;
}

void WorldState::give_payload(std::vector<std::byte>&& bytes) noexcept {
    // The capacity check means push_back never allocates, so it can't throw.
    if (spare_payloads_.size() < 4096 && bytes.capacity() <= 2048 && spare_payloads_.capacity() > spare_payloads_.size()) {
        spare_payloads_.push_back(std::move(bytes));
    }
}

bool WorldState::unread(std::uint64_t handle) const {
    const auto found = sockets.find(handle);
    return found != sockets.end() && !found->second.queue.empty();
}

}  // namespace detail

std::expected<UdpSocket, Error> Machine::udp(Endpoint local) {
    auto id = world_->bind(index_, local);
    if (!id) {
        return std::unexpected(id.error());
    }
    return UdpSocket(*world_, *id);
}

UdpSocket::UdpSocket(UdpSocket&& other) noexcept
    : world_(other.world_), id_(std::exchange(other.id_, 0)) {}

UdpSocket& UdpSocket::operator=(UdpSocket&& other) noexcept {
    if (this != &other) {
        if (id_ != 0) {
            world_->close_socket(id_);
        }
        world_ = other.world_;
        id_ = std::exchange(other.id_, 0);
    }
    return *this;
}

UdpSocket::~UdpSocket() {
    if (id_ != 0) {
        world_->close_socket(id_);
    }
}

WakeId UdpSocket::wake_id() const noexcept { return WakeId{id_}; }

Endpoint UdpSocket::local() const noexcept { return detail::entry(world_->sockets, id_).local; }

std::uint64_t UdpSocket::dropped_too_big() const noexcept { return detail::entry(world_->sockets, id_).too_big; }

std::expected<std::uint64_t, Error> UdpSocket::dropped() const noexcept {
    return detail::entry(world_->sockets, id_).dropped;
}

std::expected<std::size_t, Error> UdpSocket::receive_batch(std::span<Datagram> slots) noexcept {
    return world_->receive(id_, slots);
}

std::expected<bool, Error> UdpSocket::send(Endpoint to, std::span<const std::byte> bytes) noexcept {
    return world_->send(id_, to, bytes);
}

std::expected<void, Error> UdpSocket::connect(Endpoint peer) noexcept {
    world_->connect(id_, peer);
    return {};
}

std::expected<bool, Error> UdpSocket::send(std::span<const std::byte> bytes) noexcept {
    return world_->send_to_peer(id_, bytes);
}

void World::set_link(const Machine& from, const Machine& to, const LinkSettings& settings) {
    state_->set_link(from.index_, to.index_, settings);
}

}  // namespace darkstar::platform
