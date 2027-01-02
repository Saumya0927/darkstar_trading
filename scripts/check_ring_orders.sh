#!/usr/bin/env bash
# Runs tests/genmc/ring.cpp through every order the C++ memory model allows, then weakens each
# release and acquire in Ring.h in turn and expects GenMC to report every one.
#   scripts/check_ring_orders.sh          GENMC=<path> when genmc is not on the PATH
set -euo pipefail
cd "$(dirname "$0")/.."

genmc=${GENMC:-$(command -v genmc || echo ../tools/genmc/build/bin/genmc)}
if [[ ! -x $genmc ]]; then
    echo "no genmc at $genmc; build it from https://github.com/MPI-SWS/genmc or set GENMC" >&2
    exit 2
fi
ring=darkstar/core/Ring.h
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

# The folder holding the Ring.h to check goes first on the include path
run() {
    timeout 120 "$genmc" --disable-estimation -- -std=c++26 -I"$1" -I. -Iplatform/common \
        tests/genmc/ring.cpp > "$work/out.txt" 2>&1
}

if ! run . || ! grep -q "No errors were detected" "$work/out.txt"; then
    cat "$work/out.txt"
    exit 1
fi
grep "complete executions" "$work/out.txt"

mapfile -t lines < <(grep -nE 'memory_order_(release|acquire)' "$ring" | cut -d: -f1)
if [[ ${#lines[@]} -lt 4 ]]; then
    echo "found only ${#lines[@]} lines with a release or acquire in $ring" >&2
    exit 1
fi
mkdir -p "$work/darkstar/core"
for line in "${lines[@]}"; do
    sed -E "${line}s/memory_order_(release|acquire)/memory_order_relaxed/" "$ring" > "$work/$ring"
    if run "$work" || ! grep -qE "Non-atomic race|Safety violation" "$work/out.txt"; then
        echo "GenMC missed the weakened order at $ring:$line" >&2
        cat "$work/out.txt" >&2
        exit 1
    fi
done
echo "every one of ${#lines[@]} weakened orders was reported"
