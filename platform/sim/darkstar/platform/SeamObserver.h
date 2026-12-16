#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace darkstar::platform {

enum class EventKind : std::uint8_t {
    step_start,
    step_end,
    early_step,
    counter_reading,
    send,
    receive,
    delivery,
    drop,
    append,
    flush_start,
    flush_done,
    freeze_start,
    freeze_end,
    program_stop,
};

inline constexpr std::uint16_t no_component = 0xFFFF;  // no program or component caused it

struct SeamEvent {
    std::int64_t time_ns;  // simulated time of the event
    std::uint16_t machine, program, component;
    EventKind kind;
    std::uint32_t channel;             // what EventRecord::detail holds
    std::span<const std::byte> bytes;  // the payload, a counter reading or a flushed length
};

// Gets every event in simulated time order. The run checks implement it.
class SeamObserver {
public:
    virtual void on_event(const SeamEvent& event) = 0;

protected:
    ~SeamObserver() = default;
};

}  // namespace darkstar::platform
