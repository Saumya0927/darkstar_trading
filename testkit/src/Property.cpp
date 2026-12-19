#include "darkstar/testkit/Property.h"

#include "darkstar/platform/Random.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace darkstar::testkit {

std::uint64_t Source::draw(std::uint64_t bound) {
    std::uint64_t value = 0;
    if (fresh_) {
        const std::uint64_t raw =
            platform::draw(seed_, platform::Stream::property, case_index_, made_.size());
        value = bound == 0 ? raw : platform::below(raw, bound);
    } else {
        value = made_.size() < replay_.size() ? replay_[made_.size()] : 0;
        if (bound != 0 && value >= bound) {
            value = bound - 1;
        }
    }
    made_.push_back(value);
    return value;
}

Gen<std::int64_t> integers(std::int64_t lo, std::int64_t hi) {
    return {[lo, hi](Source& source) -> std::int64_t {
        using Wide = __int128;
        // Count of values in the range, which wraps to 0 (unbounded) for the full 64 bit range.
        const auto span = static_cast<std::uint64_t>(static_cast<Wide>(hi) - lo + 1);
        const Wide c = source.draw(span);
        if (lo >= 0) {
            return static_cast<std::int64_t>(lo + c);
        }
        if (hi <= 0) {
            return static_cast<std::int64_t>(hi - c);
        }
        // Zigzag around 0 while both sides last (0, 1, -1, 2, -2, ...), then the longer side.
        const Wide shorter = -static_cast<Wide>(lo) < hi ? -static_cast<Wide>(lo) : hi;
        if (c <= 2 * shorter) {
            return static_cast<std::int64_t>(c % 2 == 1 ? (c + 1) / 2 : -(c / 2));
        }
        const Wide beyond = shorter + (c - 2 * shorter);
        return static_cast<std::int64_t>(hi > -static_cast<Wide>(lo) ? beyond : -beyond);
    }};
}

Gen<std::vector<std::byte>> bytes(std::size_t max_size) {
    return {[max_size](Source& source) {
        std::vector<std::byte> out(static_cast<std::size_t>(source.draw(max_size + 1)));
        for (auto& b : out) {
            b = static_cast<std::byte>(source.draw(256));
        }
        return out;
    }};
}

namespace {

constexpr std::array<std::size_t, 4> blocks{8, 4, 2, 1};
constexpr std::size_t value_edits = 65;  // to 0, then minus 2^63, 2^62, and so on down to 1

}  // namespace

std::size_t shrink_candidate_count(std::size_t choices) noexcept {
    std::size_t count = value_edits * choices;
    for (const std::size_t block : blocks) {
        count += choices >= block ? choices - block + 1 : 0;
    }
    return count;
}

bool make_shrink_candidate(const std::vector<std::uint64_t>& choices, std::size_t k,
                           std::vector<std::uint64_t>& out) {
    const std::size_t n = choices.size();
    for (const std::size_t block : blocks) {
        const std::size_t places = n >= block ? n - block + 1 : 0;
        if (k < places) {
            const auto at = static_cast<std::ptrdiff_t>(k);
            out.assign(choices.begin(), choices.begin() + at);
            out.insert(out.end(), choices.begin() + at + static_cast<std::ptrdiff_t>(block), choices.end());
            return true;
        }
        k -= places;
    }
    const std::size_t i = k / value_edits;
    const std::size_t edit = k % value_edits;
    if (i >= n || choices[i] == 0) {
        return false;
    }
    std::uint64_t lowered = 0;
    if (edit > 0) {
        // Largest steps first so lowering a value is a binary search rather than a walk
        const std::uint64_t step = std::uint64_t{1} << (value_edits - 1 - edit);
        if (step >= choices[i]) {
            return false;  // would wrap, or reach 0, which the first edit already tried
        }
        lowered = choices[i] - step;
    }
    out = choices;
    out[i] = lowered;
    return true;
}

bool simpler(const std::vector<std::uint64_t>& a, const std::vector<std::uint64_t>& b) {
    return a.size() < b.size() || (a.size() == b.size() && a < b);
}

}  // namespace darkstar::testkit
