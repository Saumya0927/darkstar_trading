#pragma once

#include "darkstar/messages/Types.h"
#include "darkstar/platform/Assert.h"
#include "darkstar/platform/Step.h"

#include <algorithm>
#include <cstdint>

namespace darkstar::venue {

// As fast as the day really went, or as fast as the machine can
enum class Pace : std::uint8_t { real, full };

// The venue's time within the replayed day. Messages before the window are due at once, since they
// only build the books, and the window's own are due once it has begun
class DayClock {
public:
    DayClock(Pace pace, messages::DayNanos window_start, std::uint64_t ticks_per_second) noexcept
        : window_start_(window_start), ticks_per_second_(ticks_per_second), pace_(pace) {
        DARKSTAR_ASSERT(ticks_per_second != 0);
    }

    void begin_window(platform::Ticks now) noexcept {
        DARKSTAR_ASSERT(!begun_);
        began_ = now;
        begun_ = true;
    }
    void played(messages::DayNanos time) noexcept { last_played_ = std::max(last_played_, time); }

    // The time to put on what an order of ours causes. It never goes back
    [[nodiscard]] messages::DayNanos now(platform::Ticks now) const noexcept {
        if (pace_ == Pace::full || !begun_) {
            return last_played_;
        }
        const auto passed = static_cast<std::uint64_t>(nanos_times_rate(now) / ticks_per_second_);
        return std::max(last_played_, messages::DayNanos{window_start_.value + passed});
    }
    [[nodiscard]] bool due(messages::DayNanos message, platform::Ticks now) const noexcept {
        if (message < window_start_) {
            return true;
        }
        if (pace_ == Pace::full || !begun_) {
            return begun_;
        }
        // Comparing products is exact, and a division for every message would be slow
        return static_cast<Wide>(message.value - window_start_.value) * ticks_per_second_ <=
               nanos_times_rate(now);
    }

private:
    // A day in ticks times a second in nanoseconds does not fit in 64 bits
    using Wide = unsigned __int128;

    // The nanoseconds since the window began, times the ticks of a second. A reading from just
    // before it began counts as its start, since a negative time would make the whole day due
    [[nodiscard]] Wide nanos_times_rate(platform::Ticks now) const noexcept {
        return static_cast<Wide>(std::max(now, began_) - began_) * 1'000'000'000;
    }

    messages::DayNanos window_start_;
    messages::DayNanos last_played_{};
    std::uint64_t ticks_per_second_;
    platform::Ticks began_ = 0;
    Pace pace_;
    bool begun_ = false;
};

}  // namespace darkstar::venue
