# Verification report

The host was an Apple silicon arm64 development Mac running macOS 26.4.1 (25E253), AppleClang 21.0.0.21000099, CMake 4.3.1 and Ninja. Hardware model lookup was unavailable in the workspace. The desktop target was built with a macOS 13.0 deployment target. Only the current host was exercised.

## 0.1.2 two-block retest

Run `./shoal_benchmark 600` in Release. The [default run](measurements/ll-600.log) completed 112,500 reads, consuming all 28,800,000 requested frames at 48 kHz with 16 voices. Each read requested 256 frames. Minimum, mean and maximum pre-read fill were 512 frames (10.67 ms). CPU was 6.26%. No underruns, missing frames or bursts occurred. Maximum worker gap was 0.661 ms. The separate offline pass measured 0.604 ms p99 and 31.18 ms maximum render time.

Both renderer and simulated device obtained Mach deadline scheduling. The reader priority changed since 0.1.1, limiting direct comparisons. Absolute deadlines, catch-up reads and queue capacity are unchanged. This is a software benchmark. For a normal-priority reader run `./shoal_benchmark 600 normal 0 legacy`. The [first control](measurements/ll-legacy.log) and [retry](measurements/ll-retry.log) showed concurrent gaps of 357 and 916 seconds on both threads, with 55,665 and 94,570 underruns respectively. The cause of those pauses is unknown. Neither control establishes uninterrupted normal-priority performance.

## Earlier checks

* The headless suite loads the four supplied files, checks canonical stability, runs the interpreter and DSP and checks exact fixture results. Every operator has at least a basic check. Noise determinism, invalid arity, duplicate IDs and instantaneous cycles have separate cases.
* The matrix checks all ordered paint pairs, neutral endpoints, simultaneous rotation, inverse deltas, nested rings, checkerboard, seams, direction-relative geometry, mirrors, branches, bridges, blocking, rendezvous, child start, mailbox overflow, random stream independence, overlapping writes, invalid moves, captured instructions and one- and one-and-a-half-sample delays. A seeded corpus mutates 2,000 expression and JSON strings.
* The CLI integration test compares JSONL across chunks and canonical save/reopen, checks malformed inputs and duplicate keys, compares float WAV bytes, and checks a recorded graph swap across chunks.
* The FIFO guard checks the normal C++ allocation path during callback reads. Worker output matches offline output at 1, 17, 63, 64, 127, 256, 511 and 1024 frames. Queue stress transfers 1,048,576 frames.
* All six headless tests passed with AddressSanitizer and UndefinedBehaviorSanitizer. Separate ThreadSanitizer binaries for tests/integration/stress.cpp and transport.cpp passed. Both TSan tests were repeated on the final source.
* The app self-test exercises the JUCE editor on the message thread. It creates A and D through editor controls, checks stepping and undo/redo, snapshots two sizes, replaces a subtree, tests invalid input, edits text and node values while playing a zero-output probe, undoes and redoes, then panics. A 1440-pixel snapshot was inspected. This does not establish acoustic playback, full screen-reader operation or a human keyboard-only workflow.

## Reproduction

```sh
cmake --preset sanitizers -DSHOAL_JSON_DIR=/path/to/json
cmake --build sanitizers
ctest --test-dir sanitizers --output-on-failure
c++ -std=c++20 -fsanitize=thread -Iinclude tests/integration/stress.cpp -o stress
./stress
c++ -std=c++20 -fsanitize=thread -Iinclude tests/integration/transport.cpp -o worker
./worker
c++ -O3 -fno-fast-math -std=c++20 -Iinclude tests/integration/benchmark.cpp -o bench
./bench 600
./bench 20 heavy
```

The benchmark uses a timed software consumer, 48 kHz, 256 frames, two-block prefill and 16 independent gate-controlled constant voices. CPU is process time divided by elapsed time. Queue fill is measured before consumption. Timing samples come from a separate offline pass of up to 12,000 blocks. The stress variant issues 16 competing writes every 64 frames. Other compilation and testing activity overlapped the measurements. These figures describe the development environment. A dedicated physical-device run is still needed.

## Stress results

| 20-second run | CPU | FIFO min / mean / max | Underruns | p99 / worst render, ms | Peak RSS, bytes |
|---|---:|---|---:|---|---:|
| Initial repeated writes | 24.87% | 0 / 466.91 / 512 | 282 | 15.565 / 128.473 | 2,408,448 |
| After skipping redundant paint rebuilds and unobserved neutral phases | 17.44% | 0 / 510.16 / 512 | 11 | 0.878 / 1.102 | 2,228,224 |

The stress run missed the zero-underrun goal. Rendering was faster in the second trial. Load and thread scheduling also varied between trials.

## Ten-minute baseline

The long trial started before the repeated-write optimization. The simple program performs no writes.

The 600.001-second run consumed 8.75% CPU, with 0 / 502.356 / 512 frames minimum / mean / maximum in the FIFO. It recorded **1,663 underruns** over 112,500 simulated callback requests. Offline p99 was 0.759 ms and the maximum was 5.890 ms. Peak process RSS was 2,031,616 bytes. The target was zero underruns. This run failed that target. The software consumer sleeps to absolute deadlines and can issue multiple reads close together after a scheduling delay. The test measures the full worker/consumer path and does not isolate the cause of the underruns. Hardware playback was not measured.

A separate 30.001-second trial of the final source without concurrent build jobs recorded 11 underruns at 9.96% CPU. Queue fill was 0 / 509.565 / 512, p99 was 1.115 ms, maximum 13.171 ms and peak RSS 2,113,536 bytes. Even the lighter-load trial missed the target.

## Follow-up reliability measurements

The loaded pair ran simultaneously during other compilation activity. They used the revised producer scheduling before the later inspection and command-queue changes. The isolated run and stress run used the packaged 0.1.1 Release benchmark. No deadline, missed read, missing sample or underflow count was removed. The three columns in each FIFO measurement give minimum, mean and maximum available frames.

| Trial | Seconds | Reserve frames | CPU | FIFO | Underruns | Missing frames | Render p99 / max ms | Peak RSS bytes |
|---|---:|---:|---:|---|---:|---:|---:|---:|
| Paired low latency | 600 | 512 | 7.71% | 0 / 499.59 / 512 | 2172 | 534656 | 0.744 / 15.569 | 2736128 |
| Paired 128 ms | 600 | 6144 | 7.85% | 0 / 6083.14 / 6144 | 321 | 77824 | 0.729 / 14.323 | 2768896 |
| Isolated 128 ms | 600 | 6144 | 10.53% | 0 / 6114.36 / 6144 | 213 | 51008 | 0.904 / 10.993 | 3162112 |
| Repeated writes 128 ms | 20 | 6144 | 15.18% | 2304 / 6122.19 / 6144 | 0 | 0 | 3.986 / 92.672 | 2359296 |
| Isolated 500 ms | 600 | 24000 | 10.78% | 7744 / 23959.90 / 24000 | 0 | 0 | 0.802 / 24.917 | 2949120 |

The 0.1.1 high-latency run consumed 28,800,000 frames without missing a sample. Its maximum worker gap was 154.899 ms. Its maximum consumer gap was 96.666 ms. The simulator issued 885 sub-millisecond reads. None underflowed. This pass required a larger prefill. It does not satisfy the two-block latency goal.

In the isolated 128 ms trial, the maximum worker gap was 204.027 ms, and the maximum consumer gap was 204.310 ms. Of 213 underflows, 164 occurred on sub-millisecond reads. The loaded pair had consumer gaps of about 338 ms. These gaps exceed the available reserve. The data do not distinguish OS scheduling pauses from whole-machine stalls. Other activity differed across runs, so they cannot isolate the effect of the scheduling change.

## Playback on this Mac

Three explicit device checks used MacBook Air Speakers through Core Audio at 48,000 Hz, 512 frames per callback, with two active output channels. The device reported 1,620 samples of output latency. The final signed package used the default two-block prefill (1,024 frames). It delivered 96,000 stereo frames in 188 callbacks, with peak 0.025. Both channels matched the independent offline render exactly. FIFO underflows, missing frames and reported driver xruns were all zero. Maximum worker gap was 649.6 microseconds in that check. No microphone was used. This verifies the callback data delivered to the selected output, not acoustic output in the room. The hardware checks last two seconds each. The ten-minute tests use software callbacks.

## Follow-up checks

* The release suite includes a failed replacement test that verifies the destination and temporary-file cleanup, plus location checks for invalid expressions.
* The transport test verifies queue order, late flags, cancellation, format changes, the consumed-frame snapshot and a 64-block burst in 500 ms mode.
* Draft 2020-12 schema validation used Python jsonschema 4.23.0. All fixtures passed and four invalid zero-ID variants failed as expected. Run python3 tests/integration/schema.py from the repository with jsonschema installed.
* The matrix covers the 96-bit intermediate timing path, maximum uint32 signal ID, resuming a suspended fish, reusing dead slots, expression folding and fixed decimal printing.
* The packaged JUCE self-test covers live and copied body properties alongside the previously tested UI workflows.

See [Playback.md](Playback.md) for commands and interpretation. Raw logs are in [measurements](measurements).

## 0.1.2 packaged device test

Two launches returned no captured audio, as did a control with 0.1.1. Running `caffeinate -diu ./Shoal.app/Contents/MacOS/Shoal --device-test` succeeded on MacBook Air Speakers at 48 kHz with two 512-frame blocks. All 96,000 stereo frames matched the offline engine across 188 callbacks. Peak 0.025, zero underruns, zero missing frames, zero new driver xruns. Maximum worker gap 281.9 µs. The test compares callback data and makes no acoustic measurement.

## 0.1.5 source comparison

From the source root run `python3 tests/integration/compare_extended.py /path/to/SHLsp_extended` using upstream commit a0f0c62a745c25996c160fd8744f12937a186612. The harness verifies the source checksum and compiles the upstream evaluator cases in a temporary directory. It supplies a controlled edge to both implementations at frames 0, 40000 and 80000. The comparison is before master gain. The 96,000 mono values matched exactly at 48 kHz, peak 0.490091. This does not establish hardware parity or general equivalence of either language.
