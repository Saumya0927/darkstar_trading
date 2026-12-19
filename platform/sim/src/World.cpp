#include "darkstar/platform/World.h"

#include "darkstar/platform/Assert.h"
#include "darkstar/platform/Random.h"
#include "darkstar/platform/Tables.h"
#include "darkstar/platform/internal/WorldState.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <limits>
#include <string>

namespace darkstar::platform {

namespace detail {

namespace {

constexpr std::int64_t never = std::numeric_limits<std::int64_t>::max();
constexpr std::int64_t hot_base_ns = 100;      // fixed cost of each hot step
constexpr std::int64_t off_path_base_ns = 1000;  // and of each off path step
constexpr std::int64_t hot_idle_ns = 10'000;     // idle hot components spin, so step them soon
constexpr std::int64_t idle_ns = 1'000'000;

// Lambdas, so the heap operations inline the comparison.
constexpr auto held_later = [](const Held& a, const Held& b) noexcept {
    const std::int64_t at = a.record.time_ns;
    const std::int64_t bt = b.record.time_ns;
    return at != bt ? at > bt : a.sequence > b.sequence;
};

constexpr auto timed_later = [](const Timed& a, const Timed& b) noexcept {
    return a.time != b.time ? a.time > b.time : a.sequence > b.sequence;
};

constexpr std::size_t held_compact_after = 4096;  // released entries kept before the run is trimmed
constexpr std::size_t held_bytes_compact_after = 1 << 20;

std::uint64_t core_entity(const CoreState& core) {
    return (std::uint64_t{core.machine} << 16) | static_cast<std::uint16_t>(core.core);
}

}  // namespace

WorldState::WorldState(const WorldConfig& c)
    : config(c),
      early_ppm_(below(draw(c.seed, Stream::scheduler, 1, 0), 2) == 0
                     ? 0
                     : 1 + below(draw(c.seed, Stream::scheduler, 1, 1), 1000)) {
    log.configure(c.ring_records, c.sink);
    spare_payloads_.reserve(4096);
}

// Components go first, while the queues their destructors' seam calls reach still exist.
WorldState::~WorldState() { programs.clear(); }

Machine& WorldState::add_machine(std::string_view name) {
    const auto index = static_cast<std::uint32_t>(machines.size());
    machines.push_back(MachineState{.name = std::string(name),
                                    .clock = MachineClock(config.seed, index, config.realtime_start_ns),
                                    .handle = nullptr,
                                    .address = 0x0A00'0001U + index});
    machines.back().handle.reset(new Machine(*this, index));
    // Unless a test sets it, each machine's disk holds 64 to 512 GiB, more than any run fills.
    constexpr std::uint64_t gib = 1ULL << 30;
    const std::uint64_t drawn = 64 * gib + below(draw(config.seed, Stream::disk, index, 0), 448 * gib + 1);
    disks.push_back(DiskState{config.disk_bytes != 0 ? config.disk_bytes : drawn});
    return *machines.back().handle;
}

Runner& WorldState::new_program(Machine& machine, std::string_view name) {
    MachineState& m = machines[machine.index_];
    const auto id = static_cast<std::uint32_t>(programs.size());
    programs.push_back(ProgramState{.name = std::string(name),
                                    .runner = nullptr,
                                    .machine = machine.index_,
                                    .index = m.programs++});
    programs.back().runner = std::make_unique<Runner>(machine);
    Program& program = programs.back().runner->program();
    program.world_ = this;
    program.id_ = id;
    return *programs.back().runner;
}

void WorldState::add_component(std::uint32_t program, Placement placement, int core, Slot* slot,
                               std::string_view type) {
    // A running step holds a reference into the component table, which growing would move.
    DARKSTAR_ASSERT(running == none && "a component added during a step");
    ProgramState& p = programs[program];
    const MachineState& m = machines[p.machine];
    const auto known = std::find_if(cores.begin(), cores.end(), [&](const CoreState& c) {
        return c.machine == p.machine && c.core == core;
    });
    const auto core_slot = static_cast<std::uint32_t>(known - cores.begin());
    if (known == cores.end()) {
        CoreState state{p.machine, core};
        state.next_freeze_ns = quantile(freeze_gap_ns(),
                                        to_ppb(draw(config.seed, Stream::freeze, core_entity(state), 0)));
        cores.push_back(state);
    }
    components.push_back(ComponentState{program, p.machine, p.components++, core, core_slot,
                                        placement, slot,
                                        m.name + "/" + p.name + "/" + std::string(type)});
    cores[core_slot].members.push_back(static_cast<std::uint32_t>(components.size() - 1));
    index_dirty_ = true;
}

void WorldState::register_wake(std::uint32_t program, const void* component, WakeId handle) {
    for (std::uint32_t i = 0; i < components.size(); ++i) {
        ComponentState& c = components[i];
        if (c.program == program && c.slot->address() == component) {
            c.wake_handles.push_back(handle.value);
            if (const auto socket = sockets.find(handle.value); socket != sockets.end()) {
                socket->second.waiters.push_back(i);
            }
            return;
        }
    }
    DARKSTAR_ASSERT(false && "wake_on for a component its runner does not own");
}

std::int64_t WorldState::local_time(std::uint32_t machine) const noexcept {
    if (running != none && components[running].machine == machine) {
        return local_ns;
    }
    return now_ns;
}

void WorldState::seam_call(std::int64_t cost_ns) noexcept {
    if (running != none) {
        ++seam_calls;
        local_ns += cost_ns;
    }
}

Ticks WorldState::read_counter(std::uint32_t machine) {
    seam_call(0);
    const Ticks counter = machines[machine].clock.counter_at(local_time(machine));
    std::array<std::byte, sizeof counter> bytes{};
    std::memcpy(bytes.data(), &counter, sizeof counter);
    emit_seam(EventKind::counter_reading, machine, 0, bytes);
    return counter;
}

void WorldState::stop_program(std::uint32_t program, int code) {
    ProgramState& p = programs[program];
    if (p.stopped) {
        return;
    }
    p.stopped = true;
    ++stopped_programs_;
    p.exit_code = code;
    if (!index_dirty_) {
        for (std::uint32_t i = 0; i < components.size(); ++i) {
            if (components[i].program == program) {
                refresh(i);
            }
        }
    }
    const std::int64_t at = local_time(p.machine);
    // The record names a component only when one of this program's own stopped it.
    const bool own = running != none && components[running].program == program;
    emit(EventKind::program_stop, p.machine, program, own ? running : none,
         static_cast<std::uint32_t>(code), {}, at);
}

void WorldState::fail(std::string reason) { failures.push_back(std::move(reason)); }

void WorldState::schedule(Timed timed) {
    timed.sequence = sequence_++;
    timed_.push_back(std::move(timed));
    std::push_heap(timed_.begin(), timed_.end(), timed_later);
}

void WorldState::emit(EventKind kind, std::uint32_t machine, std::uint32_t program,
                      std::uint32_t component, std::uint32_t channel,
                      std::span<const std::byte> bytes, std::int64_t time,
                      std::optional<std::uint64_t> payload_hash) {
    EventRecord record{};
    record.time_ns = time;
    record.payload_hash = bytes.empty() ? 0 : payload_hash ? *payload_hash : hash_bytes(bytes);
    DARKSTAR_ASSERT(bytes.size() <= 0xFFFF'FFFFU && "one seam call of 4 GiB or more");
    record.size = static_cast<std::uint32_t>(bytes.size());
    record.detail = channel;
    record.machine = static_cast<std::uint16_t>(machine);
    record.program = program == none ? no_component : programs[program].index;
    record.component = component == none ? no_component : components[component].index;
    record.kind = static_cast<std::uint16_t>(kind);
    // Nothing held or emitted later can be earlier than now_ns, so if nothing is held at now_ns
    // this event is already in order and skips the hold.
    if (looping_ && time == now_ns &&
        (held_head_ == held_.size() || held_[held_head_].record.time_ns > time) &&
        (held_late_.empty() || held_late_.front().record.time_ns > time)) {
        if (config.observer != nullptr) {
            config.observer->on_event(SeamEvent{record.time_ns, record.machine, record.program,
                                                record.component, kind, record.detail, bytes});
        }
        log.append(record);
        return;
    }
    hold(record, bytes);
}

void WorldState::hold(const EventRecord& record, std::span<const std::byte> bytes) {
    const std::int64_t time = record.time_ns;
    std::size_t at = 0;
    if (config.observer != nullptr && !bytes.empty()) {
        at = held_bytes_.size();
        held_bytes_.insert(held_bytes_.end(), bytes.begin(), bytes.end());
        held_live_ += bytes.size();
    }
    const Held h{sequence_++, record, at};
    if (held_.size() == held_head_ || held_.back().record.time_ns <= time) {
        held_.push_back(h);
    } else {
        held_late_.push_back(h);
        std::push_heap(held_late_.begin(), held_late_.end(), held_later);
    }
}

void WorldState::emit_running(EventKind kind, std::uint32_t channel, std::span<const std::byte> bytes,
                              std::optional<std::uint64_t> payload_hash) {
    const ComponentState& c = components[running];
    emit(kind, c.machine, c.program, running, channel, bytes, local_ns, payload_hash);
}

void WorldState::emit_seam(EventKind kind, std::uint32_t machine, std::uint32_t channel,
                           std::span<const std::byte> bytes, std::optional<std::uint64_t> payload_hash) {
    if (running != none && components[running].machine == machine) {
        emit_running(kind, channel, bytes, payload_hash);
    } else {
        emit(kind, machine, none, none, channel, bytes, local_time(machine), payload_hash);
    }
}

void WorldState::release_before(std::int64_t time) {
    for (;;) {
        const bool from_run = held_head_ < held_.size() && held_[held_head_].record.time_ns < time;
        const bool from_late = !held_late_.empty() && held_late_.front().record.time_ns < time;
        if (!from_run && !from_late) {
            break;
        }
        Held h{};
        if (from_run && (!from_late || held_later(held_late_.front(), held_[held_head_]))) {
            h = held_[held_head_++];
        } else {
            std::pop_heap(held_late_.begin(), held_late_.end(), held_later);
            h = held_late_.back();
            held_late_.pop_back();
        }
        if (config.observer != nullptr) {
            const std::span<const std::byte> bytes(held_bytes_.data() + h.bytes_at, h.record.size);
            config.observer->on_event(SeamEvent{h.record.time_ns, h.record.machine, h.record.program,
                                                h.record.component,
                                                static_cast<EventKind>(h.record.kind),
                                                h.record.detail, bytes});
            held_live_ -= h.record.size;
        }
        log.append(h.record);
    }
    if (held_head_ == held_.size()) {
        held_.clear();
        held_head_ = 0;
    } else if (held_head_ > held_compact_after && 2 * held_head_ > held_.size()) {
        held_.erase(held_.begin(), held_.begin() + static_cast<std::ptrdiff_t>(held_head_));
        held_head_ = 0;
    }
    if (held_live_ == 0) {
        held_bytes_.clear();
    } else if (held_bytes_.size() > held_bytes_compact_after && held_bytes_.size() > 2 * held_live_) {
        // Copy the payloads still held to a fresh buffer, so it never grows without bound.
        std::vector<std::byte> fresh;
        fresh.reserve(2 * held_live_);
        const auto keep = [&](Held& h) {
            const auto from = held_bytes_.begin() + static_cast<std::ptrdiff_t>(h.bytes_at);
            h.bytes_at = fresh.size();
            fresh.insert(fresh.end(), from, from + h.record.size);
        };
        for (std::size_t i = held_head_; i < held_.size(); ++i) {
            keep(held_[i]);
        }
        for (Held& h : held_late_) {
            keep(h);
        }
        held_bytes_.swap(fresh);
    }
}

bool WorldState::all_stopped() const { return stopped_programs_ == programs.size(); }

// Equal start times are broken by a seeded draw keyed by the component and its own step count,
// so other components' steps never shift it.
std::uint64_t WorldState::tie_of(std::uint32_t id) {
    const std::uint64_t count = components.data()[id].steps;
    if (tie_draw_step_.data()[id] != count) [[unlikely]] {
        tie_draw_.data()[id] = draw(config.seed, Stream::scheduler, (1ULL << 32) | id, count);
        tie_draw_step_.data()[id] = count;
    }
    return tie_draw_.data()[id];
}

bool WorldState::runs_before(std::uint32_t a, std::uint32_t b) {
    if (b == none) {
        return true;
    }
    if (a == none) {
        return false;
    }
    if (start_[a] != start_[b]) {
        return start_[a] < start_[b];
    }
    if (start_[a] == never) {
        return a < b;
    }
    const std::uint64_t ta = tie_of(a);
    const std::uint64_t tb = tie_of(b);
    return ta != tb ? ta < tb : a < b;
}

void WorldState::rebuild_index() {
    const auto n = static_cast<std::uint32_t>(components.size());
    const auto k = static_cast<std::uint32_t>(cores.size());
    start_.assign(n, never);
    tie_draw_.resize(n);
    tie_draw_step_.resize(n, not_drawn);
    core_best_.assign(k, none);
    leaves_ = 1;
    while (leaves_ < k) {
        leaves_ *= 2;
    }
    tree_.assign(std::size_t{2} * leaves_, none);
    for (std::uint32_t i = 0; i < k; ++i) {
        tree_[leaves_ + i] = i;
        scan_core(i);
    }
    for (std::size_t node = leaves_ - 1; node >= 1; --node) {
        const std::uint32_t l = tree_[2 * node], r = tree_[2 * node + 1];
        tree_[node] = core_before(l, r) ? l : r;
    }
    freeze_leaves_ = leaves_;
    freeze_tree_.assign(std::size_t{2} * freeze_leaves_, none);
    for (std::uint32_t i = 0; i < k; ++i) {
        freeze_tree_[freeze_leaves_ + i] = i;
    }
    for (std::size_t node = freeze_leaves_ - 1; node >= 1; --node) {
        const std::uint32_t l = freeze_tree_[2 * node], r = freeze_tree_[2 * node + 1];
        freeze_tree_[node] = freeze_before(l, r) ? l : r;
    }
    index_dirty_ = false;
}

// Members share the core's free time, so one pass finds the core's next component.
void WorldState::scan_core(std::uint32_t core_slot) {
    const CoreState& core = cores[core_slot];
    const ComponentState* const comps = components.data();
    const ProgramState* const progs = programs.data();
    std::int64_t* const starts = start_.data();
    const std::int64_t free = core.free_ns;
    std::uint32_t best = none;
    std::int64_t best_start = never;
    std::uint64_t best_tie = 0;
    bool best_tie_known = false;
    for (const std::uint32_t id : core.members) {
        const ComponentState& c = comps[id];
        const std::int64_t start = progs[c.program].stopped ? never : std::max(c.ready_ns, free);
        starts[id] = start;
        if (start < best_start) {
            best = id;
            best_start = start;
            best_tie_known = false;
        } else if (start == best_start && start != never) {
            if (!best_tie_known) {
                best_tie = tie_of(best);
                best_tie_known = true;
            }
            const std::uint64_t tie = tie_of(id);
            if (tie < best_tie) {  // members rise by index, so an equal draw keeps the lower
                best = id;
                best_tie = tie;
            }
        }
    }
    core_best_[core_slot] = best;
}

bool WorldState::core_before(std::uint32_t a, std::uint32_t b) {
    if (b == none) {
        return true;
    }
    if (a == none) {
        return false;
    }
    return runs_before(core_best_[a], core_best_[b]);
}

void WorldState::refresh(std::uint32_t id) { refresh_core(components[id].core_slot); }

void WorldState::refresh_core(std::uint32_t core_slot) {
    if (index_dirty_) {
        return;
    }
    scan_core(core_slot);
    std::uint32_t* const tree = tree_.data();
    for (std::size_t node = (std::size_t{leaves_} + core_slot) / 2; node >= 1; node /= 2) {
        const std::uint32_t l = tree[2 * node], r = tree[2 * node + 1];
        tree[node] = core_before(l, r) ? l : r;
    }
}

bool WorldState::freeze_before(std::uint32_t a, std::uint32_t b) const noexcept {
    if (b == none) {
        return true;
    }
    if (a == none) {
        return false;
    }
    const std::int64_t at = cores[a].next_freeze_ns, bt = cores[b].next_freeze_ns;
    return at != bt ? at < bt : a < b;
}

void WorldState::refresh_freeze(std::uint32_t core_slot) {
    if (index_dirty_) {
        return;  // the next pick rebuilds the whole index
    }
    for (std::size_t node = (std::size_t{freeze_leaves_} + core_slot) / 2; node >= 1; node /= 2) {
        const std::uint32_t l = freeze_tree_[2 * node], r = freeze_tree_[2 * node + 1];
        freeze_tree_[node] = freeze_before(l, r) ? l : r;
    }
}

std::uint32_t WorldState::pick_component(std::int64_t& start) {
    if (index_dirty_) {
        rebuild_index();
    }
    const std::uint32_t core = tree_[1];
    const std::uint32_t pick = core == none ? none : core_best_[core];
    start = pick == none ? never : start_[pick];
    return start == never ? none : pick;
}

std::size_t WorldState::next_freeze(std::int64_t& at) const {
    const std::uint32_t pick = freeze_tree_.empty() ? none : freeze_tree_[1];
    if (pick == none) {
        at = never;
        return cores.size();
    }
    at = cores[pick].next_freeze_ns;
    return pick;
}

// A freeze that falls inside a step starts when the step ends.
void WorldState::apply_freeze(CoreState& core) {
    const std::uint64_t entity = core_entity(core);
    const std::int64_t begin = std::max(core.next_freeze_ns, core.free_ns);
    const std::int64_t length =
        quantile(freeze_ns(), to_ppb(draw(config.seed, Stream::freeze, entity, 2 * core.freezes + 1)));
    core.free_ns = begin + length;
    const auto channel = static_cast<std::uint32_t>(core.core);
    emit(EventKind::freeze_start, core.machine, none, none, channel, {}, begin);
    emit(EventKind::freeze_end, core.machine, none, none, channel, {}, begin + length);
    ++core.freezes;
    core.next_freeze_ns += quantile(
        freeze_gap_ns(), to_ppb(draw(config.seed, Stream::freeze, entity, 2 * core.freezes)));
    const auto slot = static_cast<std::uint32_t>(&core - cores.data());
    refresh_freeze(slot);
    refresh_core(slot);
}

void WorldState::run_step(std::uint32_t id) {
    ComponentState& c = components[id];
    running = id;
    local_ns = now_ns;
    seam_calls = 0;
    current.store(id, std::memory_order_release);
    emit_running(EventKind::step_start, 0, {});
    const StepResult result = c.slot->step();
    const std::int64_t end =
        local_ns + (c.placement == Placement::hot ? hot_base_ns : off_path_base_ns);
    emit(EventKind::step_end, c.machine, c.program, id, static_cast<std::uint32_t>(result.kind), {}, end);
    core_of(c).free_ns = end;
    running = none;
    current.store(none, std::memory_order_release);
    ++steps;
    ++c.steps;
    if (result.kind == StepResult::Kind::worked && seam_calls == 0) {
        fail("step contract: " + c.name + " returned worked without a seam call");
        return;
    }
    switch (result.kind) {
    case StepResult::Kind::worked:
        c.ready_ns = end;
        break;
    case StepResult::Kind::idle:
        c.ready_ns = end + (c.placement == Placement::hot ? hot_idle_ns : idle_ns);
        break;
    case StepResult::Kind::wake_at:
        c.ready_ns = machines[c.machine].clock.time_of(result.wake);
        break;
    }
    if (std::any_of(c.wake_handles.begin(), c.wake_handles.end(),
                    [this](std::uint64_t handle) { return unread(handle); })) {
        c.ready_ns = end;
    }
    refresh_core(c.core_slot);
    maybe_early_step(id, end);
}

// Sometimes steps a waiting component before its time, as a real wait can end early. The chance
// and the pick are keyed by the component that just stepped.
void WorldState::maybe_early_step(std::uint32_t after, std::int64_t at) {
    const std::uint64_t index = components[after].steps;
    if (early_ppm_ == 0 ||
        below(draw(config.seed, Stream::scheduler, (2ULL << 32) | after, index), 1'000'000) >= early_ppm_) {
        return;
    }
    std::vector<std::uint32_t> waiting;
    for (std::uint32_t i = 0; i < components.size(); ++i) {
        if (!programs[components[i].program].stopped && components[i].ready_ns > at) {
            waiting.push_back(i);
        }
    }
    if (waiting.empty()) {
        return;
    }
    const std::uint32_t chosen =
        waiting[below(draw(config.seed, Stream::scheduler, (3ULL << 32) | after, index), waiting.size())];
    ComponentState& c = components[chosen];
    c.ready_ns = at;
    refresh(chosen);
    emit(EventKind::early_step, c.machine, c.program, chosen, 0, {}, at);
}

void WorldState::run() {
    started = true;
    // A hot component spins on its core, so nothing else on that machine may share the core.
    for (const ComponentState& c : components) {
        if (c.placement != Placement::hot) {
            continue;
        }
        const auto same_core = [&](const ComponentState& other) {
            return other.machine == c.machine && other.core == c.core;
        };
        if (std::count_if(components.begin(), components.end(), same_core) > 1) {
            fail("hot core " + std::to_string(c.core) + " of " + machines[c.machine].name +
                 " is shared with another thread");
            break;
        }
    }
    looping_ = true;
    while (failures.empty() && !all_stopped()) {
        // Single writer, so a load and store replace a locked fetch_add.
        progress.store(progress.load(std::memory_order_relaxed) + 1, std::memory_order_release);
        std::int64_t step_at = never;
        const std::uint32_t pick = pick_component(step_at);
        const std::int64_t timed_at = timed_.empty() ? never : timed_.front().time;
        std::int64_t freeze_at = never;
        const std::size_t freeze_core = next_freeze(freeze_at);
        const std::int64_t t = std::min({step_at, timed_at, freeze_at});
        if (t == never || t > config.run_ns) {
            now_ns = config.run_ns;
            break;
        }
        // Every later event is at t or later and comes after these in (time, sequence) order.
        release_before(t + 1);
        now_ns = t;
        if (timed_at == t) {
            std::pop_heap(timed_.begin(), timed_.end(), timed_later);
            Timed next = std::move(timed_.back());
            timed_.pop_back();
            switch (next.kind) {
            case Timed::Kind::deliver:
                deliver(next);
                break;
            case Timed::Kind::flush_done:
                complete_flush(next);
                break;
            }
        } else if (freeze_at == t) {
            apply_freeze(cores[freeze_core]);
        } else {
            run_step(pick);
        }
    }
    looping_ = false;
    end_ns = now_ns;
    release_before(never);
    log.finish();
}

RunResult WorldState::result() const {
    RunResult r{failures.empty(), failures, end_ns, steps, {}};
    for (const ProgramState& p : programs) {
        r.exits.push_back(ProgramExit{machines[p.machine].name, p.name, p.exit_code});
    }
    return r;
}

}  // namespace detail

Ticks Clock::now() const noexcept { return world_->read_counter(machine_); }

std::uint64_t Clock::ticks_per_second() const noexcept { return MachineClock::nominal_ticks_per_second; }

void Program::stop(int exit_code) noexcept {
    DARKSTAR_ASSERT(exit_code >= 0 && exit_code <= 255);
    if (world_ != nullptr) {
        world_->stop_program(id_, exit_code);
    }
}

Runner::~Runner() = default;

void Runner::add(Placement placement, int core, std::unique_ptr<detail::Slot> slot,
                 std::string_view type) {
    DARKSTAR_ASSERT(program_.world_ != nullptr && "a simulated Runner is made by World::start");
    // Owned first, so the world never holds a slot that a failed push left dangling.
    slots_.push_back(std::move(slot));
    program_.world_->add_component(program_.id_, placement, core, slots_.back().get(), type);
}

void Runner::register_wake(const void* component, WakeId handle) {
    program_.world_->register_wake(program_.id_, component, handle);
}

int Runner::run() {
    DARKSTAR_ASSERT(false && "the world runs simulated programs; call World::run");
    return 1;
}

World::World(const WorldConfig& config) : state_(std::make_unique<detail::WorldState>(config)) {}

World::~World() = default;

Machine& World::add_machine(std::string_view name) { return state_->add_machine(name); }

std::uint32_t World::address(const Machine& machine) const {
    return state_->machines[machine.index_].address;
}

Runner& World::new_program(Machine& machine, std::string_view name) {
    return state_->new_program(machine, name);
}

void World::assemble_failed(const Machine& machine, std::string_view program, const Error& error) {
    state_->fail("assemble of " + state_->machines[machine.index_].name + "/" + std::string(program) +
                 " failed: " + std::string(operation_name(error.operation)));
}

void World::run() { state_->run(); }

RunResult World::result() const { return state_->result(); }

const EventLog& World::events() const { return state_->log; }

const std::atomic<std::uint64_t>& World::step_counter() const noexcept { return state_->progress; }

const std::atomic<std::uint32_t>& World::current_component() const noexcept {
    return state_->current;
}

std::string World::component_name(std::uint32_t id) const {
    return id < state_->components.size() ? state_->component_name(id) : std::string("none");
}

}  // namespace darkstar::platform
