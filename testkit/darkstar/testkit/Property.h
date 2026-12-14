#pragma once

#include "darkstar/testkit/Generators.h"
#include "darkstar/testkit/Seed.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace darkstar::testkit {

// Candidate edits of a failing choice sequence, numbered: delete blocks of 8, 4, 2 and 1 choices,
// then set each choice to 0, halve it, and subtract 1. One is built at a time into a reused buffer,
// so shrinking an input of n choices holds O(n) memory, not O(n^2).
std::size_t shrink_candidate_count(std::size_t choices) noexcept;
// Builds candidate k into out; false when that edit does not apply (a choice already 0).
bool make_shrink_candidate(const std::vector<std::uint64_t>& choices, std::size_t k,
                           std::vector<std::uint64_t>& out);

// Shorter first, then smaller: every accepted edit makes this order strictly smaller, so
// shrinking always ends.
bool simpler(const std::vector<std::uint64_t>& a, const std::vector<std::uint64_t>& b);

// Runs the property on cases generated from seed; returns the smallest failing value, if any.
template <class T, class P>
std::optional<T> find_failure(std::uint64_t seed, int cases, const Gen<T>& gen, P&& property) {
    for (int i = 0; i < cases; ++i) {
        Source source(seed, static_cast<std::uint64_t>(i));
        T value = gen.generate(source);
        if (property(value)) {
            continue;
        }
        std::vector<std::uint64_t> best = source.choices();
        std::vector<std::uint64_t> candidate;
        // Tries the candidates in order and starts again from the first after each accepted edit,
        // so the coarse edits near the front are always tried first; ends when none is accepted.
        for (std::size_t k = 0; k < shrink_candidate_count(best.size());) {
            if (!make_shrink_candidate(best, k++, candidate)) {
                continue;
            }
            Source replay(candidate);
            T smaller = gen.generate(replay);
            if (!property(smaller) && simpler(replay.choices(), best)) {
                best = replay.choices();
                k = 0;
            }
        }
        Source final_source(best);
        return gen.generate(final_source);
    }
    return std::nullopt;
}

template <class T, class P>
void expect_property(const char* name, const Gen<T>& gen, P&& property) {
    const std::uint64_t s = seed();
    if (const auto failure = find_failure(s, 1000, gen, property)) {
        ADD_FAILURE() << "property " << name << " fails for " << testing::PrintToString(*failure)
                      << " with seed " << s;
    }
}

}  // namespace darkstar::testkit

// A property over 1,000 generated cases, as the GoogleTest test suite.name; a failure is shrunk
// and printed with its seed.
#define DARKSTAR_PROPERTY(suite, name, generator, ...)                                             \
    TEST(suite, name) { ::darkstar::testkit::expect_property(#name, (generator), __VA_ARGS__); }
