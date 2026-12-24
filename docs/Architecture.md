# Execution and transport

The public headers are the implementation. CMake links the corresponding interface libraries. The CLI and editor both construct Project from validated JSON, then use Engine::render. Control intervals are fixed at 64 samples, even across partial spans. Machine state belongs to the renderer. The GUI synchronizes access between spans with Transport::lock. No GUI component holds a pointer into a voice.

* core.hpp defines paint, geometry, values, starts and actions.
* engine.hpp separates arrival, glyph, action, travel and departure. Ordered maps give sparse IDs a deterministic execution order. Patches are resolved against one snapshot and merged at commit.
* dsp.hpp parses calls into indexed nodes. Tap edges constrain topological order. Feed reads the prior pass. Per-voice lines are allocated on activation. Meters publish before dispatch.
* io.hpp and wav.hpp handle source and little-endian float output.
* transport.hpp contains a worker and single producer/single consumer stereo ring. The consumer publishes the count actually consumed. Pause retains the queue, mute consumes silently, and reset first disables consumption and waits for an active read to finish.
* src/desktop/audio.hpp adapts JUCE device lifecycle and delegates sample copying to Ring::pull.

Only the device callback is allocation constrained. Graph setup, tracing, snapshot copies and component labelling can take significant time on the producer. Monitor underruns when using large projects.

## Transport changes in 0.1.1

On macOS the named producer uses user-interactive QoS and monotonic Mach deadlines. The device thread only transfers audio. A separate opt-in hardware test copies already-rendered samples into preallocated memory for comparison after playback.

The 64-entry edit queue orders work by requested frame and insertion serial. Each acknowledgement returns the actual frame and a late flag. A reset increments the generation and resolves pending promises with a cancellation error. The renderer applies commands before its next span. Debugger and paused edits can apply directly at the frozen head. GUI Apply still waits for compilation and the renderer acknowledgement.

Immutable snapshots contain positions, selected stack and register data, voice readings and a shared paint vector. Paint storage is reused until the revision changes. At most 24 snapshots are retained. The display picks the latest snapshot that is no later than the consumed position. Inspection and queue operations synchronize with the worker, never the device callback. Under heavy edits or tracing the producer can still allocate or wait for a lock.

## Transport changes in 0.1.2

The worker requests preemptible Mach time constraints with a 1 ms period, 200 µs computation and 900 µs constraint. It falls back to interactive QoS. The simulator requests similar priority for its reader by default. Core Audio manages the real callback. Numeric DSP opcodes, fixed meter slots and skipping idle interpreter scans reduce worker time. Active signals continue to render every sample.
