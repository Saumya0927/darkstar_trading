#!/usr/bin/env bash
# Everything CI runs, plus the kernel tests, on the development machine. Stops at the first failure.
set -euo pipefail
cd "$(dirname "$0")/.."

current=""
trap 'echo "check.sh: FAILED at: $current"' ERR
step() { current="$*"; echo "== $current"; }

step "toolchain versions match cmake/toolchain-versions.txt"
while read -r package version; do
    [[ -z "$package" || "$package" == \#* ]] && continue
    have=$(dpkg-query -W -f='${Version}' "$package" 2>/dev/null || echo missing)
    if [[ "$have" != "$version" ]]; then
        echo "$package: installed $have, pinned $version"
        false
    fi
done < cmake/toolchain-versions.txt

for preset in debug debug-sim tsan relassert-sim release fuzz; do
    step "build $preset"
    cmake --preset "$preset" > /dev/null
    cmake --build --preset "$preset"
done

# The development machine adds the kernel label to the real sanitizer presets.
for tests in debug-dev debug-sim tsan-dev relassert-sim release fuzz; do
    step "test $tests"
    ctest --preset "$tests"
done

step "seed batch: 100,000 seeds of ping_pair, as CI runs them"
build/relassert-sim/bin/darkstar_seeds --scenario ping_pair --seeds 100000 --first 1 --jobs 8 \
    --out build/relassert-sim/seeds

step "benchmark harness self-test"
# A harness that misses a 10 ns delay, or shows one where there is none, makes every number in
# bench/log.md meaningless.
scripts/bench.sh --self-test build/release/testkit/darkstar_testkit_bench_selftest

step "layer check self-tests and mutation tool self-tests"
python3 -m unittest scripts/test_check_layers.py scripts/test_mutate.py

step "layer check"
# Nothing links the engine yet, so build it here for the hidden state check.
cmake --build --preset relassert-sim --target dhft
python3 scripts/check_layers.py --root . --build build/relassert-sim

for preset in debug debug-sim; do
    step "clang-tidy on $preset"
    run-clang-tidy-21 -p "build/$preset" -quiet "$PWD/(platform|darkstar|testkit|apps|tests)/"
done

echo "check.sh: all checks passed"
