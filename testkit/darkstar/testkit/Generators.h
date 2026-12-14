#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <tuple>
#include <utility>
#include <type_traits>
#include <vector>

namespace darkstar::testkit {

// The choices a generator draws. A fresh source draws from keyed SplitMix64; a replaying
// source returns recorded choices, clamped to each bound, and 0 once they run out, so a
// shrinker can edit the choices and replay them through any generator.
class Source {
public:
    Source(std::uint64_t seed, std::uint64_t case_index) noexcept
        : seed_(seed), case_index_(case_index), fresh_(true) {}
    explicit Source(std::span<const std::uint64_t> choices) : replay_(choices.begin(), choices.end()) {}

    std::uint64_t draw(std::uint64_t bound);  // in [0, bound); bound 0 means any 64 bit value
    const std::vector<std::uint64_t>& choices() const noexcept { return made_; }

private:
    std::uint64_t seed_ = 0;
    std::uint64_t case_index_ = 0;
    bool fresh_ = false;
    std::vector<std::uint64_t> replay_;
    std::vector<std::uint64_t> made_;
};

template <class T>
struct Gen {
    using value_type = T;
    std::function<T(Source&)> generate;
};

// Choice 0 gives the value nearest 0 in the range, and larger choices move away from it.
Gen<std::int64_t> integers(std::int64_t lo, std::int64_t hi);

Gen<std::vector<std::byte>> bytes(std::size_t max_size);

// Before each element a continue choice is drawn: 0 stops, so fewer choices mean shorter vectors.
template <class T>
Gen<std::vector<T>> vectors(Gen<T> element, std::size_t max_size) {
    return {[element = std::move(element), max_size](Source& source) {
        std::vector<T> out;
        while (out.size() < max_size && source.draw(8) != 0) {
            out.push_back(element.generate(source));
        }
        return out;
    }};
}

template <class... T>
Gen<std::tuple<T...>> tuples(Gen<T>... parts) {
    return {[... parts = std::move(parts)](Source& source) {
        return std::tuple<T...>{parts.generate(source)...};
    }};
}

template <class T, class F>
Gen<std::invoke_result_t<F, T>> map(Gen<T> inner, F f) {
    return {[inner = std::move(inner), f = std::move(f)](Source& source) {
        return f(inner.generate(source));
    }};
}

template <class T>
Gen<T> one_of(std::vector<Gen<T>> options) {
    return {[options = std::move(options)](Source& source) {
        return options[static_cast<std::size_t>(source.draw(options.size()))].generate(source);
    }};
}

}  // namespace darkstar::testkit
