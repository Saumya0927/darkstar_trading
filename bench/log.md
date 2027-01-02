# Benchmark log

Every entry follows one method: in one session, eight runs of the null control alternating with eight runs of the subject, pinned to one core with `taskset`, through `scripts/bench.sh`. A difference is shown only when every subject run's p50 lies outside the range of the control runs' p50. Times are nanoseconds per operation. Failed hypotheses are recorded with the same care as results.

## 2026-12-13: the seam's performance budget

Conditions: the development machine `dst-1` (Xeon Platinum 8260, kernel 7.0, cores not isolated), core 5, the `release` preset (`-O3`, ThinLTO), file helpers pinned to core 4, files on the machine's disk under `build/release/bench-files`.

| Benchmark | Subject p50 | Control p50 | Subject p99 | Verdict | Budget |
| :---- | :---- | :---- | :---- | :---- | :---- |
| `clock_now`: `Clock::now()` against a bare `rdtsc`, 1,000 reads per sample | 8.30 | 8.30 | 14.10 | No difference | Held: the cost of a bare `rdtsc`, 8.4 ns when first measured on this machine |
| `receive_batch`: 32 datagrams of 60 bytes waiting, one call, per packet | 441.7 | 430.9 | 624.7 | Difference shown | Over by 11 ns, 2.5 percent; see below |
| `receive_batch_parsed`: the same against a bare call that also reads each timestamp and source | 441.8 | 435.6 | 620.0 | Difference shown | Over by 6 ns, 1.4 percent; see below |
| `hot_pass`: the hot loop around an empty step that increments a counter in memory | 1.66 | 2.82 | 1.68 | Difference shown, subject faster | Held by inspection; see below |
| `append`: `File::append` of 48 bytes against a bare `write` in a process with the same threads | 1240.4 | 1487.3 | 1459.8 | No difference | Held |
| `flush_to_durable`: `start_flush` until `durable()` covers the bytes, against a bare `fdatasync` | 1,869,434 | 1,940,051 | 2,887,607 | No difference | Held: `fdatasync` at 1.8 to 2.2 ms p50 plus the helper's wake up, which is lost in its noise |
| `wake_lateness`: the step after a `wake_at` 1 ms ahead, against a bare `clock_nanosleep` with 1 ns slack | 13,757 | 11,974 | 55,158 | No difference | An earlier measurement found 9.7 to 9.9 us p50; this session measured 11 to 14 us p50 and 54 to 55 us p99 on both sides, with noisy runs up to 28 us p50 |

### Failed hypotheses and their causes

* **`append` first showed the subject 10 percent slower (1,765 against 1,605 ns).** The cause was the control, not the seam. The subject's process holds a second thread, the file's flush helper; with an idle second thread in the control's process too, both sides measure the same. The likely mechanism, not measured directly, is that Linux takes the file position lock on every `write` once a process has several threads.
* **`flush_to_durable` first showed the subject bimodal, at 1.99 ms or 2.98 ms.** `taskset` had pinned the whole process, flush helper included, to core 5, where the measuring thread spins on `durable()`. The helper waited for the spinner's time slice, about 1 ms. With the helper on core 4, as production places it off the measured cores, the subject equals `fdatasync`.
* **`receive_batch` is 11 ns per packet over a bare `recvmmsg`.** Zeroing the four 64 entry arrays on every call was the first suspect; initializing only the entries used changed nothing. Reading each datagram's kernel timestamp and source, which the bare call skips, explains about 5 ns. The remaining 6 ns per packet is attributed, without a separate measurement, to filling each `Datagram` and setting up the messages on each call. This is recorded as over budget; most of it is the seam's rule that every result carries what a replay needs.
* **`hot_pass` shows the runner faster than its bare loop.** The first bare loop measured 0.33 ns because the compiler kept its counter in a register; a bare loop whose counter lives in memory, as the runner's does, measured 2.82 ns because it reloads the component through an escaped pointer. Neither isolates the runner. The compiled hot loop does: around the inlined step it adds one load of the stop flag and one branch (`movzbl`, `testb`, `jne`), which is the budget. The 1.66 ns per pass is the empty step's own load, increment and store of its counter.

## 2026-12-13: after the performance review

Conditions as above, core 5 at least 98 percent idle before each comparison.

| Benchmark | Subject p50 | Control p50 | Verdict | Note |
| :---- | :---- | :---- | :---- | :---- |
| `empty_poll`: `receive_batch` with nothing waiting, 100 calls per sample, against a bare `recvmmsg` whose headers were built once | 423.9 before, 351.7 after | 304.7, 304.2 | Difference shown both times | The seam rebuilt all 32 message headers on every call. It now builds them once per socket and only rewrites an iovec whose buffer changed. The remaining 47 ns is that comparison over 32 slots. |
| `receive_batch_fair`: 32 datagrams waiting, per packet, against a bare call that also builds its headers and reads each timestamp and source inside the timed region | 441.6 before, 434.3 after | 440.9, 437.5 | No difference both times | The fair control for the seam. |
| `receive_batch_parsed`: the same against the bare call with headers built outside the timed region | 434.3 after | 432.7 | Difference shown, but within the noise floor below | 1.6 ns, 0.4 percent, where 6 to 11 ns was recorded before. |

### Corrections and failed hypotheses

* **The earlier `receive_batch` result, 11 ns per packet over budget, was mostly the control.** The control built its message headers outside the timed region while the seam built them inside. With both building them inside, the seam measured no difference before the header cache, and still none after.
* **A hot component's state could share a cache line with another hot component's.** Measured in the review with two hot counters on cores 2 and 3: 7.78 ns per pass when their counters shared a line against 1.64 ns when each component was aligned. Each component now has cache lines of its own.

## 2026-12-13: the simulator and the seed runner

The simulator is measured by its own throughput, not by `scripts/bench.sh`: thread CPU time of `World::run`, the minimum of five runs of each build alternating, pinned to core 6, `relassert-sim` preset. The event log hash is compared for every workload; a change meant to keep behaviour must keep it exactly.

| Workload | Before, s | After, s | Speedup |
| :---- | :---- | :---- | :---- |
| 2 machines, 4 hot idle components each, 0.5 simulated s | 0.143 | 0.079 | 1.8 |
| 4 machines, 8 hot idle components each, 0.2 simulated s | 0.558 | 0.188 | 3.0 |
| 8 machines, 8 hot idle components each, 0.05 simulated s | 1.076 | 0.157 | 6.9 |
| 100,000 round trips between two machines, off path | 0.260 | 0.120 | 2.2 |
| 100,000 round trips, hot | 0.351 | 0.170 | 2.1 |
| 1,000,000 clock reads, 10,000 per step | 0.226 | 0.057 | 4.0 |
| 1,000,000 datagrams over a lossy, duplicating link | 1.403 | 0.600 | 2.3 |
| 1,000,000 appends of 64 bytes with a flush per 100 | 0.380 | 0.180 | 2.1 |

The first stage of changes (the scheduler's core index and drawing only among tied components, held events in a sorted run with a small heap for late ones, timed actions as plain data, payloads hashed once, socket waiter lists, the destination machine from its address, cached disk file handles, clock arithmetic without 128 bit division) kept every hash identical. The second stage changed the event hash function, and with it every hash.

The seed runner ran 100 passing seeds of a fake scenario in 1.045 s on one job and 0.174 s on seven while it slept 5 ms between checks; waiting on process file descriptors instead, 0.117 s and 0.024 s, minimum of five runs each.

### Failed hypotheses

* **Hashing eight bytes at a time with the FNV multiply alone.** A multiply only carries bits upward, so a change in the top bits of a word never reaches the low half of the hash, and two such changes can cancel. The hash now folds the high half down after each multiply.
* **Resuming the shrinker from its last accepted edit.** It needed far more property calls than restarting from the first candidate, 7,762 against 459 for a 200 byte input, because the coarse edits near the front find most of the reduction. The shrinker keeps the restart order and builds one candidate at a time, so its memory stays flat: 3.2 MiB against 15 MiB for an 800 byte input, in 0.30 s against 0.79 s.

## 2026-12-13: after the second review

Conditions as in the first entry, core 5 at least 98 percent idle.

| Benchmark | Subject p50 | Control p50 | Verdict | Note |
| :---- | :---- | :---- | :---- | :---- |
| `empty_poll` | 325.1 | 304.2 | Difference shown | 352 before this round: the buffer pointers are now written without comparing them first. The first session of this comparison was too noisy to show anything (control runs from 304 to 327). |
| `receive_batch_fair` | 434.3 | 437.8 | Difference shown, under 1 percent | The seam is no slower than the fair control. |
| `send`: 32 sends of 60 bytes over loopback, per send, against a bare `sendto` with the address built once | 2,551 | 2,547 | No difference | The seam's send costs what the system call costs. |

### The method's noise floor

Two identical copies of a system call benchmark have shown "difference shown" in one session of three, 340.5 against 341.8 ns, and single runs move by about 18 ns from process to process (measured in the second review). A difference under 1 percent on a system call benchmark therefore needs a second session before anything rests on it, and `scripts/bench.sh` now says so in its verdict. The 1.6 ns result above is such a case.

### Measured in the second review

* A second hot component on the same core: the longest gap between one component's steps went from 28 us alone to 3,015 us shared. `Runner::run` now refuses a hot core that any other component of the runner uses or that the machine lists for off path threads.
* Two hot counters 64 or 128 bytes apart both cost 1.78 ns a pass, against 2.6 ns on the same cache line: 64 byte alignment is enough on this machine.
* `-march=native`: 351.4 to 341.1 ns on the old empty poll, but 324.5 to 342.9 ns on the current one, where it turns the pointer loop into AVX-512 gathers. The release flags keep the default target.
* Connecting a socket to its one peer makes a loopback send 259 ns faster (2,294 against 2,553 ns), measured with a prototype outside the seam. The seam now has a connected sending mode; its own measurement is below.

### The simulator, second round

Same method as the simulator entry above. Every event log hash was identical before and after on every workload, with and without an observer.

| Workload | Before, s | After, s |
| :---- | :---- | :---- |
| 2 machines, 4 hot idle components each | 0.080 | 0.062 |
| 4 machines, 8 each | 0.185 | 0.116 |
| 8 machines, 8 each | 0.152 | 0.065 |
| 8 machines, 32 each | 1.724 | 0.324 |
| 100,000 round trips, off path | 0.119 | 0.111 |
| 100,000 round trips, hot | 0.170 | 0.155 |
| 1,000,000 clock reads | 0.057 | 0.041 |
| 1,000,000 datagrams, lossy link | 0.606 | 0.526 |
| 1,000,000 appends | 0.179 | 0.104 |

The changes: each core keeps its first component and a tree over the cores picks the next step, with each component's tie draw computed once per step; an event at the current time with nothing held before it goes straight to the log; file bytes live in 256 KiB chunks, so an append never copies what is already written; datagram buffers are reused; the record hash is inlined.

Failed hypothesis: caching the seed's half of each keyed draw showed no difference beyond noise.

## 2026-12-13: connected sending and the bounded event log

### Connected sending

`UdpSocket::connect` and the send without an address, 60 byte datagrams over loopback, 32 sends per sample, 5,000 samples per run, eight runs of each side alternating on core 5, release build.

| Comparison | Control p50, ns | Subject p50, ns | Verdict |
| :---- | :---- | :---- | :---- |
| The seam's connected send against a bare `send` on a connected socket | 2,301.9 | 2,304.7 | No difference |
| The seam's connected send against its unconnected send | 2,547.3 | 2,299.9 | Difference shown: 247 ns, every subject run below every control run |
| The unconnected send against a bare `sendto`, after the change | 2,557.3 | 2,555.7 | No difference |
| An empty poll against a bare `recvmmsg`, after the change | 307.1 | 328.1 | 21.0 ns over the bare call, as before the change (304.2 against 325.1) |

A connected socket can be told through ICMP that an earlier datagram was refused, and the kernel reports that once in place of the next call's own result. The seam retries such a call once; the retry sits only on the error path, and the last two rows show the calls cost what they did before. The simulator charges a connected send 247 ns less than the 3.1 us of an unconnected one.

### The bounded event log file

The confirming replay's log, before and after it became a mapped ring of the most recent 1,048,576 records, with records handed over 64 at a time and the record count stored after every 64. The simulator benchmark's burst of 1,000,000 datagrams over a lossy link, about 6.7 million events, minimum thread CPU time of five alternating runs on core 6, relassert-sim libraries. The event log hash was the same in every run.

| Log | Before, s | After, s |
| :---- | :---- | :---- |
| None | 0.530 | 0.531 |
| A file on ext4 | 0.799 | 0.584 |
| A file on tmpfs | 0.675 | 0.596 |

Writing the log cost 40 ns an event before and 8 ns after on ext4. The file is now 32 MiB, where the earlier one, which kept every record, would have been about 214 MB, and a run that dies now leaves every record but its last batch: the earlier file lost everything still in the 65,536 record ring in memory, all 500 records of the test that aborts.

## 2026-12-16: the ping pair scenario

`darkstar_seeds --scenario ping_pair --seeds 20000 --jobs 4` on `relassert-sim`, three batches with different first seeds, load average about 3 at the start: 15.98, 16.16 and 16.04 s of wall time, and 65.0, 65.8 and 65.2 s of CPU (user and system, process starts included). Every one of the 60,000 seeds passed, as did 20,200 more run before them. Each run simulates 15 s, about 10 s of pinging and then the pong alone, so a run costs about 3.3 ms of CPU: about 4,500 simulated seconds per CPU second, and about 18,700 simulated seconds per wall second on 4 jobs. CI runs 100,000 seeds on 4 jobs, about 80 s here, and well inside its 10 minute budget on a runner 1.5 to 2.6 times slower than this machine (measured from CI run 49396736193).

## 2026-12-27: ITCH dispatch and filtering

Conditions: `dst-1`, core 5, the `release` preset (`-O3`, ThinLTO), load average about 0.6. `darkstar_messages_bench` maps the replayed day read only and times windows of 1,000,000 messages from byte 6,000,000,003 (message 196,173,030, regular trading hours) for 2 GiB: 70,706,022 messages, 70 samples per run, each the mean ns per message over its window. Every message in the slice is checked to be an ITCH type of its own length before timing. The control walks the same length prefixes and reads each message's first byte.

| Benchmark | Subject p50 | Control p50 | Verdict | Budget |
| :---- | :---- | :---- | :---- | :---- |
| `dispatch_book`: `dispatch_itch` with a handler for Add Order, Add Order with MPID, the two executions, Cancel, Delete and Replace, each reading the fields a book builder needs | 11.21 | 4.76 | Difference shown | Held: 15 ns |
| `view_filter`: `ItchView`'s type and locate looked up in tables of owned stocks (every eighth locate) and book changing types, without a branch | 4.95 | 4.81 | No difference | Held: 7 ns |

The release binary calls no decoder (`llvm-objdump -d`, calls to symbols matching `_ZN8darkstar8messages4itch[0-9]+decode_`); the same benchmark built in `debug`, without ThinLTO, makes 7, one per book decoder. A first version of the filter kept Add Orders for one stock with `type == add_order && locate == watched`: 9.06 ns against 5.87, because about 44 percent of messages are Add Orders and the branch on the type is close to a coin toss. The table form is the lookup a thread does before it branches on the answer.

Corrected on 2026-12-29, after review: this section first said the debug build had 30 decoder calls, a count that also matched the 23 calls to `detail::deliver`, whose names contain `decode_`; it called the table lookup the whole filter a thread runs; and it said the control moved from 5.9 to 4.8 ns between two builds. The control moves that much over time on one binary (next section), so the `view_filter` verdict above rests on a single session and is not a finding.

## 2026-12-30: ITCH benchmarks after review

Conditions: as on 2026-12-27 (`dst-1`, core 5, the `release` preset, the same slice), load average about 1.0. `scripts/bench.sh` now gives no verdict when either side's eight runs spread more than 10 percent of their median: a review on 2026-12-29 saw one `view_filter` session's control runs go 6.14 6.02 6.01 7.11 and then 4.78 4.77 4.80 4.82, on one binary, also with address randomisation off and with the slice copied into anonymous memory, and that session's verdict came from the shift. Two sessions of each benchmark:

| Benchmark | Subject p50 | Control p50 | Verdict | Budget |
| :---- | :---- | :---- | :---- | :---- |
| `dispatch_book` | 12.39, 12.42 | 4.84, 4.86 | Difference shown | Held: 15 ns |
| `view_filter` | 4.96, 4.96 | 4.86, 4.88 | No difference | Held: 7 ns |
| `filter_dispatch`: the `view_filter` lookup, then `dispatch_itch` with the book handler for the messages kept (book changing types of every eighth locate) | 7.01, 7.01 | 4.81, 4.94 | Difference shown | None |

`dispatch_book` measured 11.21 on 2026-12-27. Its handler now also reads the locate of Order Executed With Price and Order Replace; a scratch build with the old handler, alternated six times with the new one, gave 12.51 to 12.60 against 12.37 to 12.43, so the change is not the cause and the 1.2 ns is the machine's state on the two days. On 2026-12-29 three `view_filter` sessions gave a difference once and none twice, subject 4.88 to 4.97 against control 4.80 to 4.86: the lookup costs at most about 0.15 ns over the walk, the edge of what a session resolves. The release binary calls no decoder.

## 2027-01-01: the order path, and market data out of its packets

Conditions: `dst-1`, core 5, the `release` preset (`-O3`, ThinLTO), load average about 1.0, two sessions of each benchmark through `scripts/bench.sh` and a third of `decode_accepted`. `darkstar_messages_Ouch_bench` takes 200 samples a run, each 64 passes over 4,096 varied messages. Every byte written and every decoded struct is made visible to the compiler as used (`keep` in `testkit/Bench.h`), since stores nothing reads are otherwise dropped. The controls copy the same bytes with `memcpy`.

| Benchmark | Subject p50 | Control p50 | Verdict | Budget |
| :---- | :---- | :---- | :---- | :---- |
| `encode_order`: an Enter Order encoded straight into its SoupBinTCP packet, 50 bytes | 4.93, 4.93 | 1.91, 1.91 | Difference shown | Held: 10 ns |
| `decode_executed`: an Order Executed through `dispatch_from_venue`, the whole struct kept | 5.41, 5.41 | 1.42, 1.42 | Difference shown | Held: 10 ns |
| `decode_accepted`: the same for an Order Accepted, the longest common answer | 7.32, 7.31, 7.32 | 1.96, 1.96, 1.96 | Difference shown once, unstable twice | None |
| `answers`: reads of 400 bytes through the reassembler, the `well_formed` check and dispatch, half executions and the rest acceptances and cancels in random order, in ns an answer | 17.41, 17.43 | 0.86, 0.86 | Difference shown | None |
| `packets_book`: 16,384 packets of up to 1,400 bytes packed from the replayed day's slice, read, walked and dispatched to the book handler, in ns a message, against an unchecked walk | 11.07, 11.07 | 4.36, 4.37 | Difference shown | Held: 15 ns |

The two unstable sessions of `decode_accepted` each had one stray run of eight, 2.77 ns in the control and 9.08 ns in the subject; the other runs of all three sessions lie between 7.30 and 7.55 ns. `answers` costs more than the decoders alone because the types arrive in random order, which the branch in dispatch cannot predict. Before the copies' destinations were aligned to a cache line, the control of `answers` moved between 0.93 and 1.71 ns from run to run, and that of `decode_accepted` between 1.96 and 2.81; with address randomisation off, eight runs of the latter all gave 1.96. A first version of `answers` left out the check every receiver makes and measured 15.68 ns; with the check called out of line it measured 20.34 and 20.36, and `well_formed` is inline for that reason.

## 2027-01-02: the ring between two threads

Conditions: `dst-1`, writer on core 5 and reader on core 6, the `release` preset (`-O3`, ThinLTO), nothing else running, a ring of 1,048,576 slots of 64 bytes on huge pages, two sessions of each benchmark through `scripts/bench.sh`.

| Benchmark | Subject p50 | Control p50 | Verdict | Budget |
| :---- | :---- | :---- | :---- | :---- |
| `ring_burst`: 200,000 slots pushed without a pause, in ns a slot from the first push to the last slot read, against one thread copying the same slots into the same memory | 7.67, 7.65 | 5.62, 5.61 | Difference shown | Held: 15 ns |
| `ring_alone`: one slot every 2 us, from just before the push to the reader having read from it, against a single atomic value | 179, 178 | 127, 124 | Difference shown | Held: 200 ns |

All 16 runs of `ring_alone` lie between 174 and 184 ns at p50, and the medians at p99 are 263 and 200 ns. The control is one trip of a cache line between the cores; a slot needs two, the writer's count and the slot itself. A first version of the benchmark read the clock before it read the slot, which left the second trip out and gave 124 and 141 ns.

The machine has a slower state, in which both the control and the subject take 300 to 850 ns alone. It comes and goes by itself and no session in the table was in it. Asking for the slot's cache line 4, 8 or 16 slots ahead of the writer saved about 1 ns a slot in a burst in the usual state (6.2 to 6.5 ns against 7.6) and cost 25 to 97 ns a slot against 10 to 11 in the slower one, so the ring does not do it. At one message every 114 to 130 ns, `push` costs the writing thread 1 ns or less, and 48 to 73 ns in the slower state.

## 2027-01-02: replaying the day

Conditions: `dst-1`, core 5, the `release` preset (`-O3`, ThinLTO), nothing else running, rings of 1,048,576 slots and the books on huge pages, two sessions through `scripts/bench.sh`. Each run fills the books with the first 20,971,520 messages of the real day and then takes 8 samples of 1,048,576 messages.

| Benchmark | Subject p50 | Control p50 | Verdict | Budget |
| :---- | :---- | :---- | :---- | :---- |
| `replay`: a message decoded from the day ring, the book changed, and the result encoded from the book into the published ring, in ns a message, against copying the same slots from ring to ring | 156.7, 156.6 | 11.8, 11.8 | Difference shown | Held: 200 ns |

All 16 runs of the subject lie between 155.7 and 158.1 ns. The replayer fetches the order index entry of the message 16 ahead and the order of the one 8 ahead. Without that, the same work took 173 ns where it otherwise took 150, on the messages after the first 40 million.

The machine's slower state shows here too. An earlier session gave 202 to 222 ns in six of its eight runs and 160 and 173 in the other two, while its control stayed between 13.9 and 14.4. It was called unstable and is not in the table.
