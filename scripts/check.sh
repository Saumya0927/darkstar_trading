#!/usr/bin/env bash
# Everything CI runs, plus the kernel tests and the GenMC check CI leaves out. Stops at the first failure.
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

# The -dev test presets add the kernel label to debug and tsan, and the data label to release.
for tests in debug-dev debug-sim tsan-dev relassert-sim release-dev fuzz; do
    step "test $tests"
    ctest --preset "$tests"
done

step "seed batch: 100,000 seeds of ping_pair, as CI runs them"
build/relassert-sim/bin/darkstar_seeds --scenario ping_pair --seeds 100000 --jobs 8 \
    --out build/relassert-sim/seeds

step "benchmark harness self-test"
# Every benchmark result depends on the harness telling a 10 ns delay from none.
scripts/bench.sh --self-test build/release/testkit/darkstar_testkit_bench_selftest

step "ring under every order the memory model allows"
scripts/check_ring_orders.sh

step "layer check, mutation tool and golden input script self-tests"
python3 -m unittest scripts/test_check_layers.py scripts/test_mutate.py
python3 -I scripts/itch_cut.py --self-test
python3 -I scripts/mold_pack.py --self-test

step "golden inputs are what their scripts write"
scripts/check_golden_inputs.sh

step "layer check"
# Nothing links the engine, so build it here for the hidden state check.
cmake --build --preset relassert-sim --target dhft
python3 scripts/check_layers.py --root . --build build/relassert-sim

for preset in debug debug-sim; do
    step "clang-tidy on $preset"
    run-clang-tidy-21 -p "build/$preset" -quiet "$PWD/(platform|darkstar|testkit|apps|tests)/"
done

echo "check.sh: all checks passed"
