#include "darkstar/platform/Tables.h"

#include "darkstar/platform/Random.h"

#include <array>

namespace darkstar::platform {

namespace {

// Link delay, from 5 us to 1 ms with most draws near the low end; the shape between the ends is
// a choice.
constexpr std::array<QuantilePoint, 5> link_delay{{
    {0, 5'000},
    {500'000'000, 10'000},
    {900'000'000, 50'000},
    {990'000'000, 300'000},
    {1'000'000'000, 1'000'000},
}};

// Small durable writes as measured on the development machine: p50 2.0 to 2.2 ms, p99 3.0 to
// 3.6 ms, longest 7.3 ms.
constexpr std::array<QuantilePoint, 5> flush{{
    {0, 1'800'000},
    {500'000'000, 2'100'000},
    {990'000'000, 3'300'000},
    {999'900'000, 5'000'000},
    {1'000'000'000, 7'300'000},
}};

// Freeze lengths as measured on the development machine, 3,960 freezes a minute over 1,332
// minutes: the longest in a minute has a median of
// 239 us and a p99 of 2.5 ms, 5 ms or more in 5 minutes of 1,332, at most 26.5 ms.
constexpr std::array<QuantilePoint, 7> freeze{{
    {0, 10'000},
    {900'000'000, 20'000},
    {990'000'000, 50'000},
    {999'824'960, 239'000},
    {999'997'462, 2'500'000},
    {999'999'050, 5'000'000},
    {1'000'000'000, 26'500'000},
}};

// Gaps between freezes: exponential with a mean of 1/66 s, the measured rate of gaps above
// 10 us on a shielded core; points of -ln(1 - p) / 66 computed offline.
constexpr std::array<QuantilePoint, 31> freeze_gap{{
    {0, 0},
    {50'000'000, 777'171},
    {100'000'000, 1'596'371},
    {150'000'000, 2'462'408},
    {200'000'000, 3'380'963},
    {250'000'000, 4'358'819},
    {300'000'000, 5'404'166},
    {350'000'000, 6'527'014},
    {400'000'000, 7'739'782},
    {450'000'000, 9'058'136},
    {500'000'000, 10'502'230},
    {550'000'000, 12'098'601},
    {600'000'000, 13'883'193},
    {650'000'000, 15'906'396},
    {700'000'000, 18'242'012},
    {750'000'000, 21'004'460},
    {800'000'000, 24'385'423},
    {850'000'000, 28'744'242},
    {900'000'000, 34'887'653},
    {925'000'000, 39'246'472},
    {950'000'000, 45'389'883},
    {970'000'000, 53'129'665},
    {980'000'000, 59'273'076},
    {990'000'000, 69'775'306},
    {995'000'000, 80'277'536},
    {999'000'000, 104'662'959},
    {999'500'000, 115'165'189},
    {999'900'000, 139'550'612},
    {999'990'000, 174'438'265},
    {999'999'000, 209'325'918},
    {999'999'999, 313'988'877},
}};

}  // namespace

std::int64_t quantile(std::span<const QuantilePoint> table, std::uint64_t ppb) noexcept {
    std::size_t i = 0;
    while (i + 2 < table.size() && table[i + 1].ppb <= ppb) {
        ++i;
    }
    const QuantilePoint& a = table[i];
    const QuantilePoint& b = table[i + 1];
    if (ppb >= b.ppb) {
        return b.value;
    }
    const auto span = static_cast<__int128>(b.ppb - a.ppb);
    const auto offset = static_cast<__int128>(ppb - a.ppb);
    return a.value + static_cast<std::int64_t>((b.value - a.value) * offset / span);
}

std::uint64_t to_ppb(std::uint64_t random) noexcept { return below(random, 1'000'000'000); }

std::span<const QuantilePoint> link_delay_ns() noexcept { return link_delay; }
std::span<const QuantilePoint> flush_ns() noexcept { return flush; }
std::span<const QuantilePoint> freeze_ns() noexcept { return freeze; }
std::span<const QuantilePoint> freeze_gap_ns() noexcept { return freeze_gap; }

}  // namespace darkstar::platform
