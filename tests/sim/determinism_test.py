#!/usr/bin/env python3
"""A simulation run must be a function of its seed and nothing else.

Runs a scenario twice on one seed, the second run with its heap shifted so that every address and
every byte of reused memory differs, and asserts the same result line and the same file hashes;
then runs another seed and asserts a different log hash and a different file hash, so the hashes
are not constant. Address randomization must be on (randomize_va_space 2), or addresses would
repeat between the runs and an address dependence could hide.

usage: determinism_test.py --sim <darkstar_sim> [--scenario ping_pair] [--seed 42] [--other-seed 43]
"""

import argparse
import subprocess
import sys


def run(sim, scenario, seed, heap_shift=0):
    command = [sim, "--scenario", scenario, "--seed", str(seed), "--print-hash"]
    if heap_shift:
        command += ["--heap-shift", str(heap_shift)]
    done = subprocess.run(command, capture_output=True, text=True, timeout=600, check=False)
    lines = done.stdout.splitlines()
    result = [line for line in lines if line.startswith("result=")]
    files = sorted(line for line in lines if line.startswith("file "))
    if done.returncode not in (0, 1) or len(result) != 1:
        sys.exit(f"{' '.join(command)}: exit {done.returncode}\n{done.stdout}{done.stderr}")
    return result[0], files


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--sim", required=True)
    parser.add_argument("--scenario", default="ping_pair")
    parser.add_argument("--seed", type=int, default=42)
    parser.add_argument("--other-seed", type=int, default=43)
    args = parser.parse_args()

    with open("/proc/sys/kernel/randomize_va_space", encoding="ascii") as f:
        randomization = f.read().strip()
    if randomization != "2":
        sys.exit(f"randomize_va_space is {randomization}, not 2: addresses would repeat between runs")

    first = run(args.sim, args.scenario, args.seed)
    shifted = run(args.sim, args.scenario, args.seed, heap_shift=4096)
    other = run(args.sim, args.scenario, args.other_seed)
    failures = []
    if first[0] != shifted[0]:
        failures.append(f"seed {args.seed} gave two results: {first[0]} and {shifted[0]} (heap shifted)")
    if first[1] != shifted[1]:
        failures.append(f"seed {args.seed} gave two sets of files: {first[1]} and {shifted[1]} (heap shifted)")
    if not first[1]:
        failures.append(f"scenario {args.scenario} hashed no files")
    if first[0].split()[1] == other[0].split()[1]:
        failures.append(f"seeds {args.seed} and {args.other_seed} gave the same log hash: {first[0]}")
    if first[1] == other[1]:
        failures.append(f"seeds {args.seed} and {args.other_seed} gave the same files: {first[1]}")
    for failure in failures:
        print(f"FAIL {failure}")
    if failures:
        return 1
    print(f"deterministic: seed {args.seed} {first[0]} {first[1]}; seed {args.other_seed} {other[0]}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
