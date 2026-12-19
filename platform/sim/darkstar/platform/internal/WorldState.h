#pragma once

#include "darkstar/platform/Assert.h"
#include "darkstar/platform/EventLog.h"
#include "darkstar/platform/Machine.h"
#include "darkstar/platform/Runner.h"
#include "darkstar/platform/SeamObserver.h"
#include "darkstar/platform/World.h"
#include "darkstar/platform/internal/Clocks.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace darkstar::platform::detail {

inline constexpr std::uint32_t none = 0xFFFF'FFFF;

// Looks up a handle's state. An unknown handle is a bug, so it asserts.
template <class Map>
auto& entry(Map& map, std::uint64_t key) noexcept {
    const auto found = map.find(key);
    DARKSTAR_ASSERT(found != map.end() && "a handle the world does not know");
    return found->second;
}

struct ComponentState {
    std::uint32_t program;
    std::uint32_t machine;
    std::uint16_t index;  // within its program
    int core;
    std::uint32_t core_slot;  // its core's place in WorldState::cores
    Placement placement;
    Slot* slot;
    std::string name;  // machine/program/Type
    std::int64_t ready_ns = 0;
    std::vector<std::uint64_t> wake_handles{};
    std::uint64_t steps = 0;  // also indexes its tie and early step draws
};

struct ProgramState {
    std::string name;
    std::unique_ptr<Runner> runner;
    std::uint32_t machine;
    int exit_code = -1;
    std::uint16_t index;  // on its machine
    std::uint16_t components = 0;
    bool stopped = false;
};

struct CoreState {
    std::uint32_t machine;
    int core;
    std::int64_t free_ns = 0;  // the core runs nothing before this
    std::int64_t next_freeze_ns = 0;
    std::uint64_t freezes = 0;
    std::vector<std::uint32_t> members{};  // components placed on this core
};

struct MachineState {
    std::string name;
    MachineClock clock;
    std::unique_ptr<Machine> handle;
    std::uint32_t address;
    std::uint16_t programs = 0;
    std::uint16_t next_port = 32'768;  // walks upward, so a port just freed isn't reused at once
};

// A datagram waiting in a socket's receive buffer.
struct Queued {
    std::vector<std::byte> bytes;
    Endpoint source;
    std::int64_t kernel_time;
    std::uint64_t hash;  // the payload's, computed once at send
};

struct SocketState {
    std::deque<Queued> queue{};
    std::uint64_t charged = 0;  // bytes of the receive buffer in use
    std::uint64_t too_big = 0;
    std::uint64_t dropped = 0;  // for a full receive buffer
    std::vector<std::uint32_t> waiters{};  // components that wake on it
    std::uint32_t machine;
    Endpoint local;
    std::optional<Endpoint> peer{};  // once connected, the only source it accepts
};

// Fixed size chunks, so an append never copies old bytes and waste stays under one chunk.
class FileBytes {
public:
    static constexpr std::size_t chunk = std::size_t{1} << 18;
    std::uint64_t size() const noexcept { return size_; }
    void append(std::span<const std::byte> bytes);
    std::size_t read(std::uint64_t offset, std::span<std::byte> out) const noexcept;
    void clear() noexcept { chunks_.clear(); size_ = 0; }

private:
    std::vector<std::unique_ptr<std::byte[]>> chunks_;
    std::uint64_t size_ = 0;
};

struct DiskFile {
    FileBytes bytes;
    std::int64_t last_flush_done = 0;  // flushes of one file complete in order
    std::uint64_t flushes = 0;         // index of its next flush draw
};

struct DiskState {
    std::uint64_t capacity;
    std::uint64_t used = 0;
    std::map<std::string, DiskFile> files{};
};

struct FileHandleState {
    std::uint32_t machine;
    DiskFile* file;               // map nodes never move, and files are never erased
    std::uint64_t flush_entity;   // keys this file's flush draws
    std::uint64_t durable = 0;    // per handle, starting at 0 even for a durable file
};

struct LinkState {
    LinkSettings settings;
    std::uint64_t sent = 0;
};

// An event held until no later step can produce an earlier one. Its time is record.time_ns.
struct Held {
    std::uint64_t sequence;
    EventRecord record;
    std::size_t bytes_at;  // offset of its payload in held_bytes_, set only with an observer
};

// Something the world does at a simulated time: a delivery, or a flush completing.
struct Timed {
    enum class Kind : std::uint8_t { deliver, flush_done };
    std::int64_t time;
    std::uint64_t sequence;
    Kind kind;
    std::uint32_t machine;
    Endpoint to;                     // deliver
    Endpoint source;                 // deliver
    std::uint64_t handle;            // flush_done: the file handle
    std::uint64_t value;             // deliver: the payload's hash, flush_done: the length covered
    std::vector<std::byte> payload;  // deliver
};

class WorldState {
public:
    explicit WorldState(const WorldConfig& config);
    WorldState(const WorldState&) = delete;
    WorldState& operator=(const WorldState&) = delete;
    ~WorldState();

    Machine& add_machine(std::string_view name);
    Runner& new_program(Machine& machine, std::string_view name);
    void add_component(std::uint32_t program, Placement placement, int core, Slot* slot,
                       std::string_view type);
    void register_wake(std::uint32_t program, const void* component, WakeId handle);

    // Seam calls. Each advances the running step's own clock by its cost.
    std::int64_t local_time(std::uint32_t machine) const noexcept;
    void seam_call(std::int64_t cost_ns) noexcept;
    Ticks read_counter(std::uint32_t machine);
    void stop_program(std::uint32_t program, int code);
    void fail(std::string reason);
    void schedule(Timed timed);
    // Pass payload_hash when the caller already has it, so the bytes aren't hashed twice.
    void emit(EventKind kind, std::uint32_t machine, std::uint32_t program, std::uint32_t component,
              std::uint32_t channel, std::span<const std::byte> bytes, std::int64_t time,
              std::optional<std::uint64_t> payload_hash = std::nullopt);
    // An event of the running step, at its own time.
    void emit_running(EventKind kind, std::uint32_t channel, std::span<const std::byte> bytes,
                      std::optional<std::uint64_t> payload_hash = std::nullopt);
    // Credited to the running step if it runs on machine, else to no component.
    void emit_seam(EventKind kind, std::uint32_t machine, std::uint32_t channel,
                   std::span<const std::byte> bytes,
                   std::optional<std::uint64_t> payload_hash = std::nullopt);

    void run();
    RunResult result() const;
    std::string component_name(std::uint32_t id) const { return components[id].name; }

    // The network (Network.cpp).
    std::expected<std::uint64_t, Error> bind(std::uint32_t machine, Endpoint local);
    void close_socket(std::uint64_t id) noexcept;
    std::expected<bool, Error> send(std::uint64_t socket, Endpoint to, std::span<const std::byte> bytes);
    void connect(std::uint64_t socket, Endpoint peer) noexcept;
    std::expected<bool, Error> send_to_peer(std::uint64_t socket, std::span<const std::byte> bytes);
    std::size_t receive(std::uint64_t socket, std::span<Datagram> slots);
    void set_link(std::uint32_t from, std::uint32_t to, const LinkSettings& settings);
    bool unread(std::uint64_t handle) const;

    // The disk (Disk.cpp).
    std::expected<std::pair<std::uint64_t, std::uint64_t>, Error> open(std::uint32_t machine,
                                                                       std::string_view path,
                                                                       bool truncate);
    std::expected<void, Error> append(std::uint64_t handle, std::span<const std::byte> bytes);
    void start_flush(std::uint64_t handle, std::uint64_t covers);
    std::uint64_t durable(std::uint64_t handle) const;
    std::size_t read(std::uint64_t handle, std::uint64_t offset, std::span<std::byte> out) const;
    std::uint64_t free_space(std::uint32_t machine) const;
    void close_file(std::uint64_t handle) noexcept;

    std::vector<DiskState> disks;  // one per machine
    std::map<std::uint64_t, FileHandleState> file_handles;
    std::map<std::uint64_t, SocketState> sockets;
    std::map<std::pair<std::uint32_t, std::uint16_t>, std::uint64_t> ports;  // (machine, port): socket
    std::map<std::pair<std::uint32_t, std::uint32_t>, LinkState> links;
    std::uint64_t next_handle = 1;  // socket and file identities share this sequence

    WorldConfig config;
    EventLog log;
    std::vector<MachineState> machines;
    std::vector<ProgramState> programs;
    std::vector<ComponentState> components;
    std::vector<CoreState> cores;
    std::int64_t now_ns = 0;
    std::int64_t end_ns = 0;
    std::uint32_t running = none;
    std::uint32_t seam_calls = 0;
    std::int64_t local_ns = 0;
    std::uint64_t steps = 0;
    std::vector<std::string> failures;
    std::atomic<std::uint64_t> progress{0};
    std::atomic<std::uint32_t> current{none};
    bool started = false;

private:
    LinkState& link(std::uint32_t from, std::uint32_t to);
    std::expected<bool, Error> send_from(std::uint64_t socket, Endpoint to, std::span<const std::byte> bytes,
                                         std::int64_t cost_ns);
    void deliver(Timed& timed);
    void complete_flush(const Timed& timed);
    CoreState& core_of(const ComponentState& component) { return cores[component.core_slot]; }
    std::uint32_t pick_component(std::int64_t& start);
    std::size_t next_freeze(std::int64_t& at) const;
    void apply_freeze(CoreState& core);
    void run_step(std::uint32_t id);
    void maybe_early_step(std::uint32_t after, std::int64_t at);
    [[gnu::noinline]] void hold(const EventRecord& record, std::span<const std::byte> bytes);
    void release_before(std::int64_t time);
    bool all_stopped() const;
    // Scheduler index. Each core keeps its next component by (start, tie draw, index), and a
    // tournament tree over the cores picks the one that runs next.
    bool runs_before(std::uint32_t a, std::uint32_t b);
    std::uint64_t tie_of(std::uint32_t id);
    void rebuild_index();
    void refresh(std::uint32_t id);
    void refresh_core(std::uint32_t core_slot);
    void scan_core(std::uint32_t core_slot);
    bool core_before(std::uint32_t a, std::uint32_t b);
    bool freeze_before(std::uint32_t a, std::uint32_t b) const noexcept;
    void refresh_freeze(std::uint32_t core_slot);

    bool looping_ = false;  // in run's loop, the only place emit may skip the hold
    bool index_dirty_ = true;
    std::uint64_t early_ppm_;
    std::uint64_t sequence_ = 0;
    std::size_t stopped_programs_ = 0;
    // Held events, released in (time, sequence) order. Most arrive in order and append to held_.
    // The rest go to the held_late_ heap, and release_before merges the two.
    std::vector<Held> held_;
    std::size_t held_head_ = 0;          // the sorted run starts here
    std::vector<Held> held_late_;        // a min heap
    std::vector<std::byte> held_bytes_;  // held payloads, only while an observer is attached
    std::size_t held_live_ = 0;          // bytes of held_bytes_ not yet released
    std::vector<Timed> timed_;           // a min heap by (time, sequence)
    std::vector<std::vector<std::byte>> spare_payloads_;  // datagram buffers kept for reuse
    std::vector<std::byte> take_payload(std::span<const std::byte> bytes);
    void give_payload(std::vector<std::byte>&& bytes) noexcept;
    std::uint32_t leaves_ = 0;              // a power of two, at least the core count
    std::uint32_t freeze_leaves_ = 0;
    std::vector<std::int64_t> start_;       // per component: next start time, never if stopped
    static constexpr std::uint64_t not_drawn = ~std::uint64_t{0};
    std::vector<std::uint64_t> tie_draw_;       // per component: breaks ties between equal starts
    std::vector<std::uint64_t> tie_draw_step_;  // the step count tie_draw_ was drawn for
    std::vector<std::uint32_t> core_best_;  // per core: its member that runs first
    std::vector<std::uint32_t> tree_;       // tree_[1] is the core whose best runs next
    std::vector<std::uint32_t> freeze_tree_;  // freeze_tree_[1] is the core that freezes next
};

}  // namespace darkstar::platform::detail
