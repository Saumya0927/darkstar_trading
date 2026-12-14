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

inline constexpr std::uint16_t no_component = 0xFFFF;  // an event no component caused

struct SeamEvent {
    std::int64_t time_ns;  // simulated time of the event
    std::uint16_t machine, program, component;
    EventKind kind;
    std::uint32_t channel;             // link, socket, file or core
    std::span<const std::byte> bytes;  // what was sent, received or appended
};

// Implemented by the run checks; receives every event in simulated time order.
class SeamObserver {
public:
    virtual void on_event(const SeamEvent& event) = 0;

protected:
    ~SeamObserver() = default;
};

}  // namespace darkstar::platform
