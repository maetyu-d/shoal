# Shoal 0.5.0

See [Tidal Glass Noise](docs/Noise.md) for the four-source noise panel. Build the desktop target and launch with `--quartet` to open it.

New to Shoal? Choose **Examples → Learn, Step by Step** for [eight pieces](examples/README.md#learn-step-by-step) that go from one note to a full song.

Start with [subtractive and FM synthesis](docs/Synthesis.md#subtractive-and-fm): Examples → Sounds → Night Tide or Demo Glass Keys. For a complete arranged piece choose [Demo Spring Tide](examples/README.md#spring-tide).

Try [Tidal Glass](docs/TidalGlass.md) for a stereo demonstration of both operator groups.

Open [Crosscurrent Wanilla and Extended](docs/Synthesis.md) for live controls and new operators.

Shoal runs painted grid programs. Each fish moves independently, executes crossings and cell instructions, and can trigger a persistent instrument. The desktop application, command line, debug cursor and offline WAV renderer use the same C++20 engine.

## Playback reliability

The default two-block simulator passed ten minutes with zero underruns. Both the producer and simulated device received macOS deadline scheduling. Two normal-priority device controls suffered long pauses and failed. See [measurements](docs/Verification.md) and [Nest editor controls](docs/Keyboard.md).

## Try it

Open Shoal, choose **Examples → Grid Language → Geometry**, then **Event**. The fish waits at the colon until sample 6000. **Step** duplicates the value on its stack. **Trace** shows the crossing and stack sizes. **Stop** restores the authored start. The examples test language features. They do not contain songs.

For a first sound, start a new project, choose Nest and apply the default subtractive voice. Use Fish to set the start at (0,0) to `1 1 1/1` facing east. Place ! on (0,0) and . on (1,0) with Glyph. Choose Play at low output volume. Stop or F12 resets it. Empty programs without a wait will suspend. Hardware playback requires a working default output device.

## Build

Use CMake 3.24 or newer, a C++20 toolchain and Ninja for presets. Set the two source directory variables to local checkouts. JSON is required for the CLI. JUCE is only required for desktop.

```sh
cmake -S . -B build -DSHOAL_JSON_DIR=/path/to/json -DSHOAL_BUILD_TESTS=ON
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure

cmake -S . -B core -DSHOAL_CORE_ONLY=ON
cmake --build core
ctest --test-dir core --output-on-failure

cmake -S . -B desktop -DCMAKE_BUILD_TYPE=Release -DSHOAL_BUILD_DESKTOP=ON \
  -DSHOAL_JSON_DIR=/path/to/json -DSHOAL_JUCE_DIR=/path/to/JUCE
cmake --build desktop --config Release --target Shoal shoal_cli
```

An exact installed CMake package works in place of either local override. For a connected build explicitly enable `-DSHOAL_FETCH=ON` to fetch missing pinned packages. Add `-DCMAKE_OSX_DEPLOYMENT_TARGET=13.0` for the tested deployment setting. Presets debug, release and sanitizers accept the same overrides. Python 3 enables the additional CLI integration suite. No application startup downloads are used.

## Guide

* [The language, from the ground up](docs/Language.md)
* [Keyboard and workflow](docs/Keyboard.md)
* [Playback checks and reserve settings](docs/Playback.md)
* [CLI and replay](docs/CLI.md)
* [Architecture](docs/Architecture.md)
* [Specification](docs/Specification.md), the exact rules, including requirements still outstanding
* [Schema](docs/shoal.schema.json)
* [Verification and benchmark](docs/Verification.md)
* [Packaging](docs/Packaging.md)
* [Milestones, known gaps and release status](STATUS.md)
* [Dependencies and license notices](THIRD_PARTY.md)

## License

Copyright (C) 2026 maetyu-d. Shoal is free software under the [GNU Affero General Public License, version 3](LICENSE). It comes with no warranty. Code adapted from other projects keeps its own notices, listed in [THIRD_PARTY.md](THIRD_PARTY.md).

## Crosscurrent

Choose Examples → Earlier Pieces → Crosscurrent or launch the desktop app with --demo. Press Space to play. The [editable demo](examples/Crosscurrent.shoal) shows one fish controlling another through a signal meter. See the [walkthrough](examples/README.md).
