# darkstar_trading

darkstar_trading is a sequenced, fault tolerant, low latency trading system with its own exchange. A primary machine trades while a standby machine replays every decision the primary made. A referee decides which machine may trade, and the exchange rejects orders from a machine that has lost that right. The exchange replays a real Nasdaq trading day through the same order books our orders meet.

Every use of time, the network and the disk goes through one seam, which exists in a real version and a simulated version. The simulated version runs every machine of the system inside one process from a single seed, so any run, faults included, can be replayed exactly.

## Building and testing

The build needs clang 21 with libc++ and lld, CMake 4.2 and Ninja on Linux. Each configuration is a CMake preset:

| Preset | What it is for |
| :---- | :---- |
| `debug` | AddressSanitizer and UndefinedBehaviorSanitizer on the real seam |
| `debug-sim` | The same sanitizers on the simulated seam |
| `tsan` | ThreadSanitizer on the real seam |
| `relassert-sim` | Optimized code with assertions on, on the simulated seam, for long simulation runs |
| `release` | Optimized code with link time optimization and assertions off |
| `fuzz` | libFuzzer targets |

To build and test one configuration:

```
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
```

`scripts/check.sh` runs every check that continuous integration runs, plus the tests that need this machine's cores and timing.

## Folders

| Folder | Holds |
| :---- | :---- |
| `cmake/` | Build helpers, compiler settings, pinned dependencies, the layer rules |
| `scripts/` | The check script, the benchmark script, the layer check and the mutation tool |
| `platform/` | The seam: shared types, the real version, the simulated version, and their tests |
| `testkit/` | Test support: property tests, the benchmark harness, the seed runner |
| `darkstar/` | One folder per component of the system |
| `apps/` | One small program per process of the system |
| `tests/` | Tests of the whole system, real and simulated |
| `bench/` | The benchmark log |

## Licence

This repository is published so that it can be read. All rights are reserved, and it is not licensed for reuse.
