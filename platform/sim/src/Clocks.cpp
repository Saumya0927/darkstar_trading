#include "darkstar/platform/internal/Clocks.h"

#include "darkstar/platform/Assert.h"
#include "darkstar/platform/Random.h"

namespace darkstar::platform {

namespace {

constexpr std::uint64_t nominal = MachineClock::nominal_ticks_per_second;
constexpr std::int64_t ns_per_second = 1'000'000'000;
constexpr std::uint64_t counter_start_limit = 1ULL << 44;
// 2020-01-30 13:30 UTC, the open of the replayed Nasdaq day.
constexpr std::int64_t realtime_start_ns = 1'580'391'000LL * ns_per_second;

// Rates are drawn per seed into one of three bands: in 90 percent of seeds every machine is
// within 5 ppm of nominal, in 8 percent within 0.5 percent, in 2 percent the fastest may run up
// to 1.9 times the slowest. The failover protocol tolerates clocks that differ by less than a
// factor of 2, because its grace period is at least twice its lease, so seeds stay inside that.
std::uint64_t draw_rate(std::uint64_t seed, std::uint32_t machine) noexcept {
    const std::uint64_t band = below(draw(seed, Stream::clock, 0, 0), 100);
    const std::uint64_t raw = draw(seed, Stream::clock, 1 + machine, 0);
    if (band < 90) {
        const std::uint64_t spread = nominal * 5 / 1'000'000;
        return nominal - spread + below(raw, 2 * spread + 1);
    }
    if (band < 98) {
        const std::uint64_t spread = nominal * 5 / 1'000;
        return nominal - spread + below(raw, 2 * spread + 1);
    }
    const std::uint64_t lo = nominal * 1'000 / 1'378;
    const std::uint64_t hi = nominal * 1'378 / 1'000;
    return lo + below(raw, hi - lo + 1);
}

}  // namespace

MachineClock::MachineClock(std::uint64_t seed, std::uint32_t machine_index) noexcept
    : machine_(machine_index),
      rate_(draw_rate(seed, machine_index)),
      offset_(below(draw(seed, Stream::clock, 1 + machine_index, 1), counter_start_limit)),
      realtime_ns_(realtime_start_ns +
                   static_cast<std::int64_t>(below(draw(seed, Stream::clock, 1 + machine_index, 2),
                                                   2'000'001)) -
                   1'000'000) {}

// Split at whole seconds, so no 128 bit division is needed: floor(e * rate / 1e9) equals
// (e / 1e9) * rate + floor((e % 1e9) * rate / 1e9), and the second product stays below 2^64.
Ticks MachineClock::counter_at(std::int64_t time_ns) const noexcept {
    DARKSTAR_ASSERT(time_ns >= base_ns_ && "a counter reading from before the counter started");
    const auto elapsed = static_cast<std::uint64_t>(time_ns - base_ns_);
    constexpr auto second = static_cast<std::uint64_t>(ns_per_second);
    Ticks whole = 0;
    Ticks ticks = 0;
    if (__builtin_mul_overflow(elapsed / second, rate_, &whole) ||
        __builtin_add_overflow(whole, (elapsed % second) * rate_ / second, &ticks) ||
        __builtin_add_overflow(ticks, offset_, &ticks)) {
        return ~Ticks{0};  // saturates, never wraps
    }
    return ticks;
}

std::int64_t MachineClock::time_of(Ticks counter) const noexcept {
    if (counter <= offset_) {
        return base_ns_;
    }
    const auto ticks = static_cast<unsigned __int128>(counter - offset_);
    const unsigned __int128 ns = (ticks * ns_per_second + rate_ - 1) / rate_;
    const auto limit = static_cast<unsigned __int128>(INT64_MAX - base_ns_);
    return base_ns_ + static_cast<std::int64_t>(ns > limit ? limit : ns);
}

// Split the same way, at whole multiples of the nominal rate.
std::int64_t MachineClock::kernel_time_at(std::int64_t time_ns) const noexcept {
    DARKSTAR_ASSERT(time_ns >= 0 && "simulated time starts at 0");
    const auto t = static_cast<std::uint64_t>(time_ns);
    const std::uint64_t scaled = t / nominal * rate_ + t % nominal * rate_ / nominal;
    return realtime_ns_ + static_cast<std::int64_t>(scaled);
}

void MachineClock::restart(std::uint64_t seed, std::uint64_t restart_index,
                           std::int64_t now_ns) noexcept {
    offset_ = below(draw(seed, Stream::clock, 1 + machine_, 3 + restart_index), counter_start_limit);
    base_ns_ = now_ns;
}

}  // namespace darkstar::platform
