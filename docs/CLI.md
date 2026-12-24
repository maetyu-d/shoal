# Command line

Run these commands from the repository with the executable on PATH.

```sh
shoal_cli validate tests/fixtures/geometry.shoal --json
shoal_cli inspect tests/fixtures/geometry.shoal --body 0 0
shoal_cli trace tests/fixtures/geometry.shoal --frames 6001 --jsonl --fish 1
shoal_cli render tests/fixtures/feedback.shoal --rate 48000 --frames 65 --out meter.wav
shoal_cli canonicalize tests/fixtures/geometry.shoal --out copy.shoal
```

Use --force to replace an existing output. The trace and render commands accept --chunk N (default 256) and --rate Hz (default 48000). They execute the half-open interval starting at frame zero. Trace streams JSON Lines. --events-only suppresses continue records. Fixed samples are raw signed Q16.16. WAV is interleaved stereo IEEE float32 with no extra tail. Fixture C is a short DC metering probe. No audible pitch is expected.

Exit codes are 0 success, 2 usage, 3 source error, 4 suspension and 5 file error.

## Recorded edits

Run `shoal_cli render recording.shoal --replay --rate 48000 --frames 48000 --out replay.wav` with the sample rate used in the editor. The same flag works with trace. The optional extensions.shoalReplay object contains rate and edits. Each edit stores the actual renderer frame and a full authored document. Rendering splits spans at those frames, computes each authored diff, then applies it to the working grid. Without --replay the initial document runs alone. Recordings share the normal 16 MiB file limit.

Recorded runs can also include a resume entry with a frame and suspended fish ID. The replay engine runs these entries in their recorded order. Validation emits the failing JSON location and expression coordinates when available. Invalid samples that cannot be represented as finite values are rejected.
