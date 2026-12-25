# Shoal 0.4.0 • Apple silicon development build

The default two-block simulator passed ten minutes with zero underruns. Both the producer and simulated device received macOS deadline scheduling. Two normal-priority device controls suffered long pauses and failed. See [measurements](docs/Verification.md) and [Nest editor controls](docs/Keyboard.md).

## Open release requirements

* The user-selectable 500 ms prefill trades control latency for stability. Low-latency operation during long scheduling stalls is unresolved. The next regression case is a sustained hardware run with independent producer and Core Audio timestamps.
* The worker can allocate when editing, tracing, activating graphs and rebuilding geometry. The DSP budget is conservative in some places and does not measure every allocator overhead. Apply waits for acknowledgement. The callback stays lock-free.
* Numeric IDs still use uint32 aliases internally. The debug event cursor retains a five-second safety cap. Edits between atomic debug phases cannot be reconstructed by a frame-only recording. Some edge cases in repeated same-frame binding, source diagnostics, warning coverage and accessibility remain unverified.
* No independent acoustic, full screen-reader, physical device hot-swap, long hardware stress or exhaustive UI/fuzz test was performed. Apple silicon macOS 26.4.1 only. Intel, Windows and Linux CI definitions have not been run remotely. No Windows binary was produced. Signing is ad hoc, without Developer ID or notarization. Revision-two extensions remain out of scope.

## Historical milestone log

M0 • Ninja, local dependencies. cmake -B build -DSHOAL_JSON_DIR=... then cmake --build build and ctest --test-dir build. Smoke passed. Next fixture parsing.
M1 • Four fixture round trips, ring and palette passed. Next VM continuations.
M2 • A/D, loop budget, fractions and arithmetic passed. Next concurrent writes.
M3 • Snapshot B in both orders and rendezvous passed. Next feedback and DSP.
M4 • C, chunk parity, DSP forms, arity and cycle checks passed. Next FIFO.
M5 • Release arm64 JUCE app linked. FIFO guard, worker parity, reset and million-frame queue passed. Hardware unverified. Next canvas and stepping.
M6 • Five suites and app --self-test passed. Editor recreated A and D, stepped, undid and redid edits and rendered at two widths. Next live graph edits.
M7 • Live nested operand replacement and text edit, undo, redo, panic, rejected graph, captured glyph and crossfade tests passed. Next packaging and verification.
M8 • Development package built for macOS arm64. App self-test, signature verification, six headless suites under ASan/UBSan and separate queue/worker TSan checks passed. See docs/Verification.md for scope, measurements and failures.

M8 release check • All six Release suites passed. The packaged app passed --self-test and the packaged CLI passed the integration suite. The ten-minute 16-voice simulated baseline recorded 1,663 underruns during concurrent builds and tests. The 20-second optimized write stress run recorded 11. The zero-underrun performance gate remains open. Next diagnostic case is a dedicated real-device timing run with worker wake latency and callback cadence recorded separately.

The final 30-second baseline without concurrent builds also recorded 11 underruns. See docs/Verification.md.

## Follow-up • transport reliability

Reopened M5/M8. Original hardware path had no counters beyond FIFO underflow. The benchmark used absolute deadlines without reporting callback bursts. Investigating worker scheduling and buffer reserve separately. Keep original two-block test for comparison.
Initial scheduling change • high-priority macOS producer and monotonic wait. The 15-second 512-frame trial had zero underruns, 5.49 ms maximum worker gap. Started matched 600-second two-block and 128 ms reserve tests. Both use the original absolute deadline consumer.
MacBook Air Speakers • actual CoreAudio playback, 48 kHz, 512-frame blocks, device output latency reported as 1620 samples. 96,000 stereo frames compared across 188 callbacks. Peak 0.025, zero sample differences, zero FIFO underflows, zero driver xruns. This verifies the device path up to the output buffer, not room acoustics.
Follow-up • bounded renderer command queue, late flags, cancellation on reset, configurable reserve, immutable audible snapshots and independent Draft 2020-12 fixture validation implemented. Queue/format/snapshot tests and four positive/negative schema pairs passed.
Follow-up • tested large clock products, 32-bit signal IDs, suspension retry, dead-slot reclamation without ID reuse, foldable arithmetic, expression round trips and diagnostic source location. Added painted-body live/copy insertion and subtree drop previews to Nest.

Release candidate 0.1.1 • ASan and UBSan passed six suites including expanded semantic checks. The desktop smoke test passed with nested body slots enabled. Added reset-safe suspended-fish retry and replay. Added an independent schema runner, failed-replacement regression and CI build definitions for Windows, Linux and macOS. Non-local CI has not run.

0.1.1 package verification • all six Release tests passed, including failed atomic replacement and diagnostic location tests. Queue stress and transport passed ThreadSanitizer. The signed app passed --self-test. The second --device-test on the signed app matched 96,000 frames across 188 callbacks on MacBook Air Speakers with zero driver xruns, missing samples or FIFO underruns. The 20-second 128 ms write stress case passed with zero underruns.

Loaded paired trials completed • 600 seconds each at 48 kHz / 256 frames. Two blocks recorded 2,172 underflows and 128 ms recorded 321. Consumer stalls reached 338 ms during concurrent builds. The signed app passed another Core Audio device check. Starting a dedicated 128 ms trial of the packaged executable with no competing builds.
Isolated packaged run • 600 s, 128 ms reserve, 213 underruns, 51,008 missing frames. Worker and consumer gaps both reached 204 ms. Testing an opt-in 500 ms high protection mode for this workload.

Final benchmark • packaged 500 ms mode ran 600.001 seconds with 16 voices, 48 kHz, 256 frames. All 112,500 reads completed with zero underruns and zero missing frames. This is an optional high-latency pass. The default two-block performance requirement remains open. Final CoreAudio test on signed app passed all 96,000 stereo frames with zero driver xruns.

Final verification • all six Release and ASan/UBSan suites passed, plus TSan worker and queue checks. Package contains the desktop application, CLI, benchmark, fixtures, playback guide and raw results.

Crosscurrent demo • added an editable example and embedded File menu entry. A 30-second CLI trace at 48 kHz confirmed both signal-dependent branches without faults.
The Crosscurrent standalone app passed the desktop self-test including the second route indicator. Verified the rendered UI snapshot.

## Low-latency pass
Reopened the two-block failure. Keep exactly 512 queued frames at 48 kHz / 256, preserve all missed reads and absolute deadlines. First measure producer scheduling and remove work from render spans, then run the ten-minute gate before editor changes.

Audio candidate • Precompiled DSP opcodes, fixed meter slots, bounded Mach time constraints for renderer and simulated device. The 25 s probe reported 0 underruns, 512 minimum fill, 0.191 ms p99 offline render. Both macOS deadline requests were accepted. The simulator keeps absolute deadlines, callback count, catch-up reads and frame counters. Added a legacy normal-priority consumer option for comparison.
Six Release suites passed including exact scalar/span parity. Started the isolated 600-second Release gate with no buffer override. Required 112,500 callbacks and 28,800,000 stereo frames.
Two-block deadline run passed • 600 s, 16 voices, 48 kHz, 256-frame callbacks, target 512. All 28,800,000 frames consumed. Zero missing frames. Starting 600 s comparison with original consumer priority and identical renderer.
Legacy control interrupted • both threads had a 357 s gap, 55,665 catch-up underruns. Retaining all counts. Retrying without changing any settings.
Control retry • 916.4 s gap on both threads, 94,570 missed reads. No clean legacy comparison. Deadline run passed the default 512-frame gate. Starting graphical editor improvements after the benchmark.
Nest editor builds with operator menus, subtree navigation, numeric drafts and linked selections. Added desktop checks for selection, wrapping, draft isolation and invalid input recovery.
All six Release and six ASan/UBSan tests passed. Desktop self-test passed including the new Nest checks. Inspected the 1280 × 820 preview. Packaging 0.1.2 for device verification.
Packaged 0.1.2 device check • Two attempts captured zero frames. The previous 0.1.1 package also captured zero. With caffeinate -diu for the test, Core Audio on MacBook Air Speakers passed at 48 kHz, 512-frame callbacks and 1,024 queued frames. All 96,000 stereo frames matched offline, 188 callbacks, no underruns, missing frames or new driver xruns. Maximum worker gap 281.9 µs. This verifies two seconds of callback output only. Sleep and resume remain unverified.

## Graphical editing • 0.1.3
Building explicit placement for occupied slots, including keyboard and click alternatives to dragging. Preserve IDs and validate each proposed tree before updating the draft.
Added a placement toolbar with Swap, Move here, Mix here and Cancel, compiler-validated destinations, branch highlighting and draft-only keyboard actions. Checking integration and placement tests.

0.1.3 built and ad hoc signed for Apple silicon. Added graphical hover previews, keyboard placement, cancellation and compiler checks. Move and Mix leave zero at the source. Apply stays disabled during placement. Six Release and six ASan/UBSan suites passed, including the placement matrix. Desktop self-test passed with Crosscurrent, including preview isolation, invalid targets, keyboard Mix, Swap and draft discard. Inspected the placement screenshot. Physical mouse gestures were not separately tested. The benchmark and device results above are from 0.1.2. No changes to audio engine or scheduling in 0.1.3.

## Crosscurrent Synth
Separate demo project with a parallel pulse layer, adjustable width and level, and the original gate, envelope and RMS branch. Adding Nest startup and a graphical Apply/Undo regression.
Six Release tests and desktop tests passed. Verified both routes by trace, pulse slider Apply and Undo by desktop test, and packaged startup in the running app with the correct instrument, anchor and 0.18 slider selected. Playback left stopped.

## 0.1.4 synthesis
Added FM, state-variable filters, saturation and ADSR to the graph compiler and Nest. Checking transfer functions and envelope timing before connecting live controls.
FM project validated. CLI trace shows Fish 2 taking the west path at frame 36,000 and east at 270,000. Added live parameter binding for up to six numeric leaves, 25 Hz drag coalescing, end-of-gesture flush and grouped undo. Added desktop tests for live edits with playback running.
0.1.4 Release and ASan/UBSan suites passed (six each). Desktop self-test passed including three live updates, grouped Undo while running, and the FM branch check. Inspected the Nest screenshot. Signed the standalone Crosscurrent FM build ad hoc and verified the signature. No new hardware or 10-minute benchmark run for this revision. Independent Shoal operators, no Shlisp compatibility claim.

## 0.1.5 • Fish and Shlisp port
Using pblasser/shbobo 652fa52ce0e46e027d601f3a3ad5d82889b6f8d6. Fish juliaTokes.txt and Shlisp tokes.c agree on the target operators. Port the signed Wanilla branches from shmat. Supersede the experimental independent 0.1.4 operators and keep Shoal's original operators compatible. Include both upstream notices.
Wanilla-only pass completed all six Release tests and desktop self-test. SHLsp_extended a0f0c62a745c25996c160fd8744f12937a186612 provides a separate desktop model. Ported its horse, press, reflect, zither and multi-stage envelope into Extended. Added a separate project and regression checks. Retained the MIT notice.
Combined Release suites passed 6/6. Desktop regression and ASan/UBSan matrix passed. Direct comparison with the pinned Extended evaluator returned zero maximum absolute error over 96,000 frames (horse, press and envelope with aligned trigger edges). Fixed optional multiplier labels and compact parameter captions after reviewing the screenshots.
Final Release tests passed 6/6. Desktop checks passed again after the label adjustment. Both patches validated and took both branches in CLI traces. Crosscurrent Wanilla.app is ad hoc signed for Apple silicon. No physical Shnth validation, new ten-minute benchmark or speaker verification for this release.

## Tidal Glass • 0.1.6
Combined the eight Wanilla and five Extended operators in a stereo patch using the existing Crosscurrent grid. CLI validation passed. Fish 2 took the west and east routes at frames 36,000 and 270,000. Added six bound controls, four live presets and desktop regression checks.
Release tests passed 6/6. Desktop test checked four 300,000-frame stereo renders, peaks 0.026195, 0.033699, 0.022752 and 0.031781. Verified live preset change and Undo with transport running. Inspected the 1440 × 900 Nest view and verified the ad hoc signature. No physical speaker or long-duration benchmark run for this demo.

## Quartet
Sound supplied four consecutive eight-second phrases. Retain the audio as the melodic source. Process each through all four Tidal Glass signal paths, then rotate the assignments every eight seconds. The fourth phrase includes some backing sound.
Recording-based approach cancelled before packaging. Removed the file player and audio-input processing code from the project. Switching to note input with four live graphs and sample-clock preset rotation. No audio material will be included.
Quartet now uses Sound-derived event timings and detected pitch classes. C-major sieve admits 0, 2, 4, 5, 7, 9, 11. No sample data is embedded. Each line passes to the next live preset at eight-second boundaries. Pitch-class candidates are from a single generated take, not independent uniform draws.
Desktop Quartet test passed a complete 32-second cycle at 48 kHz. Peak magnitudes 0.05106, 0.05578, 0.05705 and 0.05817. Inspected the live assignment display. This test used offline callback buffers, with no physical speaker check.

## 0.1.8 • Noise modulation
Removing all pitch events from this build. Four independent audio-rate noise sources modulate sustained voices. Retain the 8 s preset rotation and 32 s refresh, with per-source depth, update rate, smoothing and stepped or interpolated motion.
Packaged self-test passed 32 seconds at 48 kHz offline including hold, interpolation, smoothing, zero depth, independent seeds, pass boundaries and refresh. Preview exposed a misencoded plus-minus symbol. Simplified the heading.
Final ad hoc signed app passed the offline checks again. Peaks 0.07603, 0.04490, 0.04582 and 0.04208. No speaker check. No audio recordings or event assets included.

## 0.2.0 • More Shlisp operators
Added 27 signed Wanilla operators from pblasser/shbobo 0bb75845bf951015bbfbabb5dbc4ae91d8e1cba4: noise, grains, strings, water, sequencing, sampling, dynamics and bitwise shaping. Added Nest menus, live grain and feedback sliders, step editing for togo and ladder, and the Undertow demo.
Release tests passed 6/6. ASan/UBSan matrix passed. Desktop and Quartet self-tests passed. The five existing demos render byte-identical to 0.1.8 over 10 seconds at 48 kHz. Undertow matches across 64, 256 and 1000 frame chunks. No speaker check, ten-minute benchmark or physical Shnth comparison.

## 0.2.0 • Subtractive and FM
Ported 20 more SHLsp_extended a0f0c62 operators and made them the main synthesis set, with subtractive and FM starting voices and the Night Tide and Glass Keys demos. shenv retriggers from clocks, and Shlisp byte inputs accept envelope and sequence values.
compare_fish.py matched the unmodified source engine with zero difference on 30 patches of 96,000 frames. No speaker check or ten-minute benchmark.

## 0.2.0 • Spring Tide
Added a 64-bar arranged demo: twelve instruments on a 64 × 70 grid, cued by twelve timeline fish. Rendered 136 seconds at 48 kHz offline, through the loop point, with no faults or clipping, about 24% of one core. Measured notes were within 10 cents and drum onsets within 4 samples of the grid. No speaker check.

## 0.2.0 • Moving between views
Added a strip with Canvas, Nest, Trace and Grid setup tabs, Back and Forward, a part list and Fit. Nest, Trace and Grid moved there from the tool rail. Nest now opens the part under the cursor even when the shape is not the anchored one. Unapplied sound edits survive a change of part or view. The desktop self-test covers these paths at full and minimum window size.

## 0.2.0 • Editing notes
Added a Note tool for grids laid out as rows of bars. Dragging or arrow keys change pitch, length and position, and the start marker, release action and anchor follow. The rules live in `include/shoal/notes.hpp` with unit tests, including random edits read back from the saved form. The desktop self-test drags with mouse events and edits during playback. Shapes in a note row now open their own part even when two parts share a colour.

## 0.2.0 • Resizable panels
The side panel, Bodies and Expression panes now have draggable dividers, title bars and frames. Sizes persist in preferences and clamp to the window. Trace and Grid setup no longer show the paint swatches. The Tidal Glass Noise window resizes from 940 x 640 up to 2600 x 1700. The desktop self-test drags each divider and checks the layout at three window sizes.

## 0.2.0 • Fish in any direction
A fish can now hold any heading from 1 to 512 cells across and down. `dir` accepts eight compass names or `[across, down]`, and the `heading` action steers during playback. The Fish tool aims by dragging. Added the Crosswinds demo. Unit tests cover 224 angles, wrapping, walls, mirrors and file round trips. Sound over 10 seconds and traces over 2 seconds match the previous engine exactly for all 13 earlier examples and fixtures. Files that use the new headings do not open in older builds. The JSON schema was updated by hand and not checked, because `jsonschema` is not installed here.

## 0.2.0 • Sounds on the grid
Instruments can be shown and edited in grid cells through an optional `patch` position. `include/shoal/patch.hpp` derives the layout from the expression text, which stays the only source. New actions `tune` and `jump` let fish change numbers and loop. Spring Tide is now 147 x 103 with all twelve sounds on the grid. Without its three tuning fish it renders 136 seconds identically to the 64 x 70 version. The 13 other examples and fixtures match the previous engine exactly over 10 seconds of sound and 2 seconds of trace. Files that use these fields do not open in older builds. No speaker check.

## 0.2.0 • Lanes
An instrument may own lanes: painted rows whose bar heights set numbers of its sound, read by the fish that plays its notes. Spring Tide is now 147 x 146, one band per part with notes, lanes and sound on shared rows, 15 lanes in all. With lanes left out it renders 136 seconds identically to the 64 x 70 version. Fourteen earlier pieces match the previous engine exactly over 10 seconds of sound and 2 seconds of trace. Tests cover timing, gliding, block size, live drawing, fish that paint lanes, row insertion and file round trips. The three tuning fish were replaced by lanes. The `tune` action remains. No speaker check.

## 0.2.0 • Layered squares
A cell can carry eight stacked values: a stated height and seven lane slots. A sound can be shown one operator per cell in the same row. `notes::pack` converts rows of bars, lane rows and sound blocks to this form and removes empty rows. Spring Tide went from 147 x 146 to 65 x 24 cells and renders 136 seconds identically. New lanes are stacked, so inserting rows was removed. Fourteen earlier pieces match the previous engine exactly. Files with stacked values do not open in older builds. No speaker check.

## 0.2.0 • Loops
Notes, stacked lanes and sounds now follow a fish round any closed loop, corners included. Stacked lanes are read from the square the fish is on. `notes::bend` turns rows that jump back into rings of the same length. The 64-bar song renders 136 seconds identically after bending. The rows and spread-out versions remain as examples.

## 0.2.0 • One field
The inside of a loop is its sound. New action `play` lets a drifting fish keep a part going, set its numbers from the square it is on, and be turned by the pitch of the part's note. New action `cue` starts a loop on the beat. New fish property `drift`, and lanes may have names. Spring Tide is 54 x 40: twelve loops, their fields and five drifting fish, with no separate arrangement, clocks or waiting signals. Fourteen earlier pieces and both older versions of the song match the previous engine exactly. Unit tests cover steering, starts, values, walls, block size and files. The desktop self-test edits inside loops. No speaker check.

## 0.2.0 • Wakes, meetings, new parts, export
Fish property `wake` moves lane values along a drifting fish's route, in the running grid only. The app can write them into the document. Drifting fish that meet exchange headings, and new action `meet` starts a loop after a meeting. The canvas shows playing and queued loops, the values under each fish, steering and meetings. `notes::addLoop` and File → New part make a loop, its field and its fish in a selected rectangle. File → Export audio writes a WAV from a background thread. Fourteen earlier pieces and both older versions of the song match the previous engine exactly. No speaker check.

## 0.2.0 • A loop owns what it encloses
`notes::enclose` in `loops.hpp` finds each closed route and the cells inside it. The engine plays every enclosing loop when a drifting fish arrives, and holds loop fish at their start until visited, so `play` and `cue` squares are no longer needed. They remain valid. Loops nest and share a cell's seven values. Spring Tide went from 1540 action squares and 15 actions to 74 and 4, on a 44 x 40 grid with the drums nested. `addLoop` writes no actions inside and accepts a rectangle inside another loop. Pieces without drifting fish are unaffected: fourteen earlier pieces and both row versions of the song match exactly. No speaker check.

## 0.2.0 • Projects as images
Save writes a PNG of the grid with the project in an iTXt chunk, keyword `Shoal project`, and `load` accepts it in the app and `shoal_cli`. `png.hpp` checks the chunk's CRC. The app is the only writer, because it draws the picture. `.shoal` files are unchanged. Tests cover exact return, every truncation, damaged bytes and images without a project.

## 0.2.0 • One notation
Actions have a text form in `say.hpp`, used by Act in the editor, with instruments by name and shared actions found by content. `(dial name value low high)` in an expression is a number with a name and range. `decode` gives a matching lane that name and range, `notes::growDials` adds lanes for new dials, and `notes::setRange` writes a range back into the text. Spring Tide's 53 lanes are written as dials and render byte-identical to the version without. The JSON file form of actions is unchanged.

## 0.2.0 • Editing sounds on the grid, Acid Breaks
In Look a piece of a sound can be rewritten, changed, wrapped or removed where it sits. The side panel lists every part and what it is doing. The window is laid out on one set of columns and grid lines show over coloured squares. New demo Acid Breaks.

## 0.2.1 • Menu bar, lessons, New Part fix
Commands are in a native macOS menu bar, or under a Menu button elsewhere, with one table of shortcuts behind both. Added a Settings window and copy and paste of squares. Eight lessons go from one note to a full song, Acid Breaks. New Part in the File menu failed in 0.2.0 because its number was read as a recent file. The app now reports the project's version.

## 0.2.2 • Language guide
docs/Language.md is a guide from one square up to whole pieces, with a chapter on building sounds and lists of every sound piece. The specification moved to docs/Specification.md. The guide test runs each of the guide's 62 examples. Help links to the guide.

## 0.3.0 • Plain synthesis pieces
Twelve pieces in everyday units: `sawtooth` (rounded at its jump), `tri`, `fm`, `note`, `adsr`, state-variable `low`, `high` and `band`, `drive`, `chorus`, `reverb` and the root piece `pan`. Note names on bars follow `note` and the new tones. Three more ready-made voices. Unit tests measure pitch, filter slopes, envelope stages, sides, reverb tail and memory. Earlier pieces render as before. No speaker check.

## 0.3.1 • Lantern Reef
A demo of nine parts and two drifting fish, with blast beats and a chopped break running at twice the tempo, that uses all twelve plain sound pieces, in the Examples menu and with `--reef`. The pad's loop is the edge of the grid and encloses the rest. The guide explains how touching notes behave with `adsr`. No speaker check.

## 0.4.0 • More plain synthesis pieces
Twelve more: `super`, `hollow` and `tear` tones, `pluck` and `chime`, a four-stage `deep` filter, `vowel`, `glide`, `strike`, `crush`, `phaser` and `echo`, with four more ready-made voices. Note names follow the new tones and `glide`. Unit tests measure pitch to 6 cents, ring times, filter slope, vowels, glide and echo times. Each costs under 1% of a core. Earlier pieces are unchanged. No speaker check.

## 0.4.0 • Shared room, limiter, recorded sounds
`(send sound amount)` feeds one stereo room owned by the engine, sized by `settings.room` (default 0.8, written only when changed). The output is limited at full level with a 20 ms hold and 200 ms release, in place of clipping. `clipped` still counts samples over full level before the limiter. Projects hold up to 16 mono sounds of 20 seconds under `samples`, as base64 16-bit, shared between copies of a project. `(sample name strike speed start)` plays one with four-point interpolation. `readWav` reads 8 to 32-bit and float WAV. File → Import Sound… and Examples → Sounds → Chopped. Projects that use neither render as before: all 21 earlier examples match 0.3.1 exactly. No speaker check. Versions before this cannot open a file with `samples` or `room`.

## Unreleased • Drowned Radio
A demo of eight parts and three drifting fish that uses all twelve pieces below with `sample` and `send`, in the Examples menu and with `--radio`. Its recording was rendered from Shoal. Peak 0.175 and no clipped samples over 133 seconds. No speaker check.

## Unreleased • Drums, movement, grains and mixing
Twelve more plain pieces: `kick`, `snare` and `hat`, `fall`, `drift` and `beats` (seconds at the project's tempo), `morph`, `grains` (four overlapping pieces of a stored sound), `squash`, `duck` (keyed by any signal, such as another fish's `meter`), `tone` and `shift`, with four more ready-made voices. Note names follow `morph`. Unit tests measure decay times, pitch, tempo, band levels in decibels, and that `grains` changes length without a click. No speaker check.
