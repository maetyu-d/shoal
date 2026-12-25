# Playback checks

## Device smoke test

With the desktop app closed, run the following from the binary package directory. This plays a quiet 440 Hz test signal for about half a second through the system default output. System volume and mute are left untouched.

```sh
./Shoal.app/Contents/MacOS/Shoal --device-test
```

The diagnostic uses a gated oscillator and sustain instruction in a temporary Shoal program. The audio callback copies the first two seconds of delivered output into a fixed-size stereo buffer. Afterward the test compares each channel against a second offline engine. It fails if the peak is zero, any sample differs, any FIFO underrun occurs, the driver reports new xruns, or the expected frames do not arrive. A driver count of -1 means unsupported. The test checks the Core Audio output path. It does not measure the loudspeaker or microphone.

## Software benchmark

Use the Release build and an otherwise idle machine for an isolated measurement.

```sh
cmake --build desktop --config Release --target shoal_benchmark
./desktop/shoal_benchmark 600 normal 0
./desktop/shoal_benchmark 600 normal 128
./desktop/shoal_benchmark 20 heavy 128
```

The third argument is the minimum reserve in milliseconds. Zero selects the original two-block target. Both modes run the same VM, signal path, absolute deadlines and callback size. The simulation does not reset its deadline when the OS deschedules the consumer. The simulated reader now requests deadline priority. Append legacy after the reserve to use ordinary reader scheduling. When the consumer falls behind, several reads may arrive in a burst. The report counts reads less than 1 ms apart and underflows on those reads. Missing frames count the actual number of zero-filled stereo frames. A partial callback still counts as an underrun.

The maximum worker gap measures time between producer loop starts while playing. The worker span includes lock acquisition and rendering. Offline p99 and worst render times are measured in a separate pass after playback. These statistics measure different operations and should not be interchanged.

## High latency playback

In the desktop application choose Stop, then Shoal → Settings → Playback reserve → 500 ms (high latency). This fills a half-second of audio before enabling the reader. The renderer still processes 64-frame spans. Parameter changes and edits can take half a second to become audible. Pause preserves the queue and panic clears it immediately. Select Two blocks again for low-latency use. The equivalent benchmark command is `./shoal_benchmark 600 normal 500` in the distribution directory. Results from a larger reserve must not be presented as passing the two-block test.
