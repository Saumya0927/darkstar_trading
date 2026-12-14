#!/usr/bin/env bash
# The measurement method: in one session, eight runs of the null control alternating with
# eight runs of the subject, pinned to one core.
#   scripts/bench.sh <binary> <name> [core] [samples]
#   scripts/bench.sh --self-test [binary]   the harness against itself
set -euo pipefail

compare() {
    local binary=$1 name=$2 core=${3:-5} samples=${4:-}
    local extra=()
    [[ -n "$samples" ]] && extra=(--samples "$samples")
    local lines=()
    for _ in 1 2 3 4 5 6 7 8; do
        lines+=("$(taskset -c "$core" "$binary" --bench "$name" --side control --core "$core" "${extra[@]}")")
        lines+=("$(taskset -c "$core" "$binary" --bench "$name" --side subject --core "$core" "${extra[@]}")")
    done
    printf '%s\n' "${lines[@]}" | python3 -c '
import statistics, sys
rows = [line.strip().split(",") for line in sys.stdin if line.strip()]
name = rows[0][0]
side = {"control": [], "subject": []}
for r in rows:
    side[r[1]].append([float(x) for x in r[2:5]])
print(f"bench {name}: {len(side["control"])} runs of each side, ns per operation")
samples = int(rows[0][5])
for label, i in (("p50", 0), ("p99", 1), ("p99.9", 2)):
    if any(v[i] != v[i] for s in side for v in side[s]):  # nan: too few samples for this tail
        print(f"  {label:5} not reported: {samples} samples per run")
        continue
    for s in ("control", "subject"):
        values = [v[i] for v in side[s]]
        print(f"  {s:7} {label:5} median {statistics.median(values):10.3f}  runs " +
              " ".join(f"{v:.3f}" for v in values))
c = [v[0] for v in side["control"]]
s = [v[0] for v in side["subject"]]
shown = min(s) > max(c) or max(s) < min(c)
# Two identical system call benchmarks have shown "different" by 1.3 ns of 340 in one session of
# three, so a difference under 1 percent needs a second session before anything rests on it.
small = abs(statistics.median(s) - statistics.median(c)) < 0.01 * statistics.median(c)
if not shown:
    print("verdict: no difference")
elif small:
    print("verdict: difference shown, under 1 percent: confirm in a second session")
else:
    print("verdict: difference shown")
'
}

if [[ "${1:-}" == "--self-test" ]]; then
    binary=${2:-build/release/testkit/darkstar_testkit_bench_selftest}
    null=$(compare "$binary" null_vs_null "${3:-5}")
    delay=$(compare "$binary" null_vs_10ns "${3:-5}")
    echo "$null"
    echo "$delay"
    grep -q "verdict: no difference" <<<"$null" || { echo "self-test: null against itself showed a difference"; exit 1; }
    grep -q "verdict: difference shown" <<<"$delay" || { echo "self-test: a 10 ns delay did not show"; exit 1; }
    echo "self-test: passed"
    exit 0
fi
compare "$@"
