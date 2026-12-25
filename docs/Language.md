# Shoal
## C++20 implementation specification for Codex

Language revision 1 • Desktop standalone • Proposed implementation contract

A fish crosses a painted boundary, computes with the shape it left and plays an instrument whose parameters can depend on the shape it enters. Two fish approaching one rectangle at right angles can use different values from the same drawing. The resulting signal can steer their next journeys.

## 1. Start here

Give Codex this entire file. The following is the initial build instruction.

> Build Shoal in C++20 using this document as the contract. Inspect the repository, applicable instructions and toolchain first. Preserve existing work. In an empty repository scaffold CMake, then implement the milestones in §16 in order. Start with the headless interpreter and the exact fixtures in §15. Run real tests after each milestone. Continue through the standalone application where the environment permits. Keep a short STATUS.md with build commands, passing tests, outstanding decisions and the next failing case. Do not substitute an animation of fish for an executing program. The editor, command line and offline renderer must run the same engine. Report anything unbuilt or untested. Do not claim platform support on the strength of a build on a different platform.

**Completion criterion.** A user can draw and edit a program, inspect why each boundary fired, construct nested instruments, run multiple independent fish, hear the result, feed signal values back into execution, change the running grid, save, reopen and reproduce a run offline.

**Scope.** Sections 2–16 define the first complete desktop release. Section 17 defines subsequent extensions. Unsupported features must produce a diagnostic. Never silently discard a recognised feature on load. No hardware, server, plugin host or network connection is required at runtime.

### Design decisions that settle ambiguities

- Travel is cell by cell. Colour instructions run on direct crossings between chromatic cells. Glyphs run on arrival, including on white.
- Geometry comes from four-connected paint. The outer edges wrap for movement only. The component labeller never joins opposite edges.
- A painted body can own an instrument through a coordinate anchor. Ordered nested expressions are stored explicitly. A hole in a drawing alone creates no function argument.
- A fish owns a persistent monophonic voice. Several fish can bind the same definition and retain independent DSP state.
- The default scheduler advances only at explicit time instructions. A separate travel cost is optional.
- The reference renderer executes the VM and DSP in chronological order on one rendering thread. A short output FIFO decouples this thread from the device. This resolves the dependency between future movement and recently rendered sound.
- The specification defines a new language. It does not require Shlisp compatibility, Shnth firmware, Piet image compatibility or a Befunge interpreter.

## 2. Build and code organisation

Target macOS 13+ on Apple silicon and Intel, Windows x64 with MSVC, and Linux x64 as a headless CI target. Use CMake 3.24+, C++20 without compiler extensions, JUCE 8.0.12 as the initial desktop dependency and a pinned nlohmann/json 3.11.3 for persistence. These are selected build pins. Verify them in the build environment. Expose local source directory overrides and find_package before optional pinned FetchContent. Make downloads opt-in. Record exact revisions and licensing requirements in THIRD_PARTY.md. Keep JUCE out of the engine. Avoid non-portable reliance on __int128. Disable fast-math.

| Target | Contents | Permitted dependencies |
|---|---|---|
| shoal_core | IDs, values, colour, geometry, grid snapshots, VM, mutation | standard library |
| shoal_dsp | expression validator, compiler, state, meters, processing | core value types |
| shoal_engine | scheduler, transactions, event log, render loop | core, dsp |
| shoal_io | JSON, imports, canonical writer, WAV | engine, JSON |
| shoal_cli | validate, trace, render, inspect | io |
| Shoal | JUCE application, editor, transport, audio adapter | io, JUCE |
| shoal_tests | CTest suites, fixtures, allocation probes | libraries under test |

Use src/{core,dsp,engine,io,cli,desktop}, tests/{unit,fixtures,integration}, docs and cmake. Public APIs go under include/shoal. Place dependency-free tests behind SHOAL_BUILD_TESTS. A core-only configuration must work without JUCE or a JSON package. Ship CMake presets for debug, release and sanitizers.

```sh
cmake -S . -B build -DSHOAL_BUILD_DESKTOP=OFF -DSHOAL_BUILD_TESTS=ON
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
cmake -S . -B desktop -DSHOAL_BUILD_DESKTOP=ON -DSHOAL_JUCE_DIR=/absolute/path/to/JUCE
cmake --build desktop --config Release --target Shoal
```

The normal headless configuration above includes JSON. Also expose SHOAL_CORE_ONLY=ON. Test offline builds with local dependencies. Never download code during application startup.

## 3. Runtime data model

Use strong ID wrappers internally. Grid coordinates start at the upper left. East adds one to x and south adds one to y. Index = y × width + x. Directions E,S,W,N encode 0,1,2,3. Normalise negative coordinates with floor modulus. All IDs are positive uint32. Zero denotes absence. Serialised IDs may be sparse. Remap them to compact slots. Newly spawned IDs increase monotonically and are never reused in a run.

```cpp
enum class Dir : std::uint8_t { E, S, W, N };
struct Point { std::int32_t x, y; };
struct Cell {
    std::uint8_t paint;   // 0 white, 1 black, 2..19 chromatic
    std::uint8_t glyph;   // 0 empty, otherwise permitted ASCII
    std::uint16_t action; // resolved index, 0 absent
};
struct Body {
    std::uint32_t first, area, perimeter, holes, neighbours;
    Point min, max;       // inclusive
};
struct Due {
    std::uint64_t frame;
    std::uint32_t fraction;
};
```

These are interface sketches. Initialise every field. Never dump C++ object memory to disk.

**Fish state.** ID, grid, position, heading, incoming heading, status, pending arrival phase, stack, 256 local registers, clock, duration multiplier, PRNG state, instrument ID, gate, trigger count, last geometry, visit counters and a circular trace. Status is ready, sleeping, blocked, waiting, suspended or dead. Keep pending continuation separate from status so resume never repeats a completed action.

**Limits.** Defaults are a 64 × 64 grid, wrapping on both axes, 120 BPM, four units per quarter, duration multiplier 1/1, 48,000 Hz and 64-frame control intervals. Supported grid dimensions 1–512 each. Up to 256 fish, 1,024 stack entries per fish, 256 registers per fish, 256 instruments, 256 nodes per instrument, expression depth 32, 4,096 actions, 4,096 pending writes at one timestamp. Budget voice memory before activation. Default total DSP arena 128 MiB. Reject excess allocations with a diagnostic. Do not preallocate the Cartesian product of every limit.

### Values

The VM stack holds signed 32-bit integers, reduced rationals with signed 32-bit numerator and positive 32-bit denominator, and signed Q16.16 samples. Tag the variants. An integral literal produces an integer. Rational arithmetic uses cross cancellation and checked 64-bit intermediates. Reduce before range checking the result. If a fixed operand occurs, convert both to Q16.16, truncate toward zero and saturate at the endpoints. Otherwise division produces a reduced rational. All other integral operations stay integral when both inputs are integers. Overflows outside fixed arithmetic and division by zero suspend the fish without consuming operands. Require integer cells, coordinates and keys. Use exact numeric zero for branches. Empty-stack operations fault, including duplication. A missing register reads as integer zero.

Optional i8 mode wraps results of integer addition, subtraction and multiplication only via floorMod(result+128,256)-128 using a wide intermediate. Grid addresses, areas, timing, PRNG and IDs retain full precision. DSP uses float32 with double phase accumulation. Body, fish, grid and signal references are typed action/AST fields in revision 1.

**Randomness.** Use xorshift32 with unsigned shifts 13 left, 17 right, 5 left, XOR after each shift. Initialise fish state to project seed XOR (fish ID × 0x9e3779b9 modulo 2^32), replacing zero by 1. Random direction uses the top two bits of the next word. Separate DSP streams use the same initialiser XOR node ID XOR instrument ID with zero correction. No wall-clock entropy. Tests must check that adding an unrelated fish leaves existing streams unchanged.

## 4. Paint and geometry

Encode paint as 2 + hue + 6 × level. Hue indices in order are red, yellow, green, cyan, blue, magenta. Levels 0,1,2 mean dark, normal, light. Base sRGB values in that order are #FF2416, #FFD600, #00C853, #00CFFF, #244BFF, #EF00AC. For dark multiply channels by 0.60. For light mix 28% white. Round channels to nearest integer, ties up. Never decode operations from rendered RGB.

Label chromatic cells of identical paint with four-neighbour flood fill in row-major order. Ignore glyphs and actions. White and black have no body. Key each body by (grid revision, first row-major cell). Resolve long-lived references through anchors. Compute the following.

| Name | Definition |
|---|---|
| a, w, h | Cell count and inclusive bounding dimensions |
| p | Number of cell sides touching a different paint or physical exterior |
| o | Four-connected components of the complement enclosed by this body. Flood from a padded bounding rectangle. All other paints count as complement |
| n | Distinct other chromatic bodies sharing at least one edge |
| ix, iy | Arrival x,y minus the body's top-left bounding coordinate |
| d | Incoming direction before any glyph. A slanted heading reads as the nearest of E,S,W,N, with E or W on a tie |
| depth, span | w,h on E/W entry and h,w on N/S entry |
| forward, lateral | E gives ix,iy. S gives iy,w−1−ix. W gives w−1−ix,h−1−iy. N gives h−1−iy,ix |
| v | Prior entries by this fish into this component, starting at zero |

Entry occurs at initial placement on colour or on changing component, including across a seam between disjoint bodies of the same paint. Snapshot entry-relative values once per entry. Increment visits after capturing v. White retains the last chromatic snapshot for instrument use. Before any entry all geometry reads zero. Preserve visit counts for identical components across edits by matching paint and exact cell membership. Changed components start at zero. Repainting under a stationary fish creates no crossing. Refresh its geometry on the next arrival if the component changed. Do not increment visits solely for a save or repaint.

Use linear labelling and compute holes lazily or cache off the device callback. Stress-test checkerboards and nested rings. Avoid a full-grid flood for every singleton. A 3 × 3 ring with white centre gives a=8, w=h=3, p=16, o=1, n=0.

## 5. Interpreter

### One arrival

1. On initial placement execute entry bookkeeping and destination instructions, with no source transition. Otherwise move to the resolved cell, saving source and destination paint, source area, incoming direction and destination instructions from the current snapshot.
2. Refresh entry geometry and current anchor if applicable. A bound voice reads the fish's last chromatic geometry at the next sample. An anchor is a candidate for Bind. Entering an anchor never implicitly replaces a voice.
3. Execute the colour operation, then the glyph, then the referenced action. Within one cell allow both glyph and action. Capture a continuation before each wait, so a colour wait resumes at the glyph and a glyph wait resumes at the action. Resume from captured instructions even after a live edit. The next departure uses the new grid. Termination skips all remaining phases.
4. Resolve departure using the resulting heading. If travel cost is positive, sleep for that many local units before resolving the move, charging once per ordinary or bridged departure. A blocked retry does not pay twice. No movement instruction advances time by default.

The initial entry uses the starting heading as its incoming direction. An arrival consumes one instruction credit even on white. A resumed phase does not charge the arrival twice. Count each action as one additional credit. Trace source, destination, paint delta, stack effect, phase, timestamp and status. Record faults before terminating a dispatch.

### Boundary table

Compute dh = floorMod(destHue−sourceHue,6), dl = floorMod(destLevel−sourceLevel,3). Skip the table if either endpoint is white or black. White breaks colour adjacency. Identical paint has no effect. A crossing uses the area A of the **departed** body. Stack effects below are written bottom to top. For binary operations pop b first, then a.

| dh | dl 0 | dl 1 | dl 2 |
|---:|---|---|---|
| 0 | Continue | Wait A | Rest A |
| 1 | Push A | Duplicate | Store |
| 2 | Add | Multiply | Read |
| 3 | Trigger | Bind | Release |
| 4 | Subtract | Divide | Write |
| 5 | Drop | Swap | Rotate |

- Wait sleeps A units. Rest lowers the gate immediately and sleeps A units. Trigger raises the gate and emits a one-sample impulse even on retrigger. Release lowers the gate without delaying.
- Duplicate maps [x] to [x,x]. Swap maps [a,b] to [b,a]. Rotate maps [a,b,c] to [b,c,a]. Drop removes one value.
- Store consumes [value,key] into local register key. Read replaces [key] by its value. Write consumes [paint,x,y] and queues a paint-only grid edit, identical to p.
- Bind uses the destination body's unique anchored instrument when present. Otherwise consume an instrument ID from the stack. Validate before changing the old voice. Binding the current definition is a no-op. Missing instrument on trigger or invalid binding is a fault. Release on an unbound fish is harmless.

### Glyphs

| Glyph | Operation |
|---|---|
| >, v, <, ^ | Set absolute heading E,S,W,N |
| / | E↔N and W↔S. A slanted heading (x,y) becomes (−y,−x) |
| reverse solidus (ASCII 92) | E↔S and W↔N. A slanted heading (x,y) becomes (y,x) |
| ? | Choose uniformly among the four headings |
| _ | Pop. Zero goes E, otherwise W |
| vertical bar (ASCII 124) | Pop. Zero goes S, otherwise N |
| # | Advance two cells on departure. Ignore the skipped cell entirely, including black. Compute colour between endpoints |
| : and $ | Duplicate and drop respectively |
| g | Replace [x,y] with snapshot paint ID |
| p | Queue [paint,x,y] as in Write |
| @ | End fish, release voice, stop dispatch |
| * | Spawn a child at this cell facing clockwise from parent's current heading |
| & | Rendezvous and exchange stack tops as specified in §8 |
| ~ | Push previous completed control interval's last mono sample for this voice as Q16.16 |
| ! | Trigger |
| . | Wait exactly one local unit |

Space in the file format denotes no glyph. Unknown characters are errors. Coordinates for g and p wrap on enabled axes, otherwise out-of-bounds access faults. Paint cannot change a glyph. Reject edits that would strand a glyph, action, anchor or live fish on black.

**Slanted headings.** A heading (x,y) is reduced by its greatest common divisor. Each step moves one cell along the longer axis. It also moves one cell along the shorter axis when the accumulated distance from the true line reaches half a cell. A fish therefore passes exactly through the cell x across and y down from where it was aimed, and never strays more than half a cell from the line. Every step costs one travel charge, including diagonal ones, so timing does not depend on the angle. Quarter turns map (x,y) to (−y,x). Repeating the current heading leaves the accumulated distance alone. Moving diagonally between two black cells that touch at a corner is allowed.

**Collisions with walls.** Try heading offsets 0,+1,+2,+3 in that order, with wrap applied independently per axis. Outside a nonwrapping edge is black. A bridge tests the landing cell at distance two on each attempt. A legal wrapped self-landing counts as a new arrival. If all fail, retain original heading and pending departure and sleep until a grid edit makes a route possible. A nonwrapping 1 × 1 cell therefore blocks. A wrapping 1 × 1 white cell without a wait exhausts its budget.

## 6. Named actions and operands

The inspector attaches one action ID per cell. Actions extend the glyph vocabulary and are part of source. The JSON form is {"id":1,"op":"push","args":[{"geo":"depth"}]}. A cell may reference a shared action. Editing offers change-all or create-copy. No executable host expressions.

An operand is an integer, {"ratio":[n,d]}, {"geo":"a"}, {"reg":0}, {"pop":true}, or {"fish":"id"}. Evaluate left to right on a temporary stack cursor. Validate the entire operation before committing pops. Literal-only fields below cannot be dynamic. String fields are literal enum values.

| op | Arguments in order | Meaning |
|---|---|---|
| push | value | Push resolved operand |
| add, sub, mul, div, dup, swap, rot, drop, store, read | none | Same as boundary operation |
| bind | instrument ID | Select directly |
| trigger, release | none | As above |
| wait, rest | positive duration | As above, allowing ratios |
| sustain | positive duration | Trigger, sleep, release just before resuming |
| rate | positive ratio or integer | Set duration multiplier for future waits |
| yield | none | Sleep until strictly next control boundary |
| sample | literal fish ID, literal channel | 0 means self. Channel mono, left, right, rms or peak |
| until | literal fish ID, literal channel, literal comparison, threshold | Resolve once, compare now then each control boundary. Comparisons lt, le, eq, ge, gt |
| sync | event ID | Await next committed signal for that ID |
| signal | event ID | Broadcast at timestamp commit |
| spawn | absolute direction index | As * with chosen heading |
| tune | step, low, high | Add step to the number of an on-grid sound at this cell, in every sounding voice and later ones. Past one limit it restarts at the other. Lasts until reset. Faults on a fixed number, warns where there is none |
| jump | x, y | On departure move to this cell instead of ahead, without travel cost. Black faults |
| heading | across, down | Travel in any direction. Values are −512 to 512 cells, not both zero. Down is positive |
| (none) | | **Enclosure.** A bound fish whose route returns to its start along arrows, at least 8 cells round and without crossing a grid edge, is a loop. It owns every cell its route encloses, by the even-odd rule. A drifting fish arriving on an owned cell acts as play for each owner, innermost first, with middle halfway between the loop's lowest and highest stated note heights, or 0 if they are equal. While the project has any drifting fish, each loop fish arriving at its start cell acts as cue 16 unless that cell holds sync, cue or meet |
| play | instrument ID, middle | Applies this square's stacked lane values to the voices of fish bound to that instrument and marks it visited. If one of them is sounding a note whose height is above middle, the arriving fish turns one sixteenth clockwise, below middle anticlockwise. Middle 0 never turns |
| cue | steps | Holds a bound fish until the next whole multiple of steps from the start at which its instrument is being visited, or has been since its last cue |
| meet | steps | As cue, but it goes on when two drifting fish have met since it last did. Two drifting fish meet when one arrives within one cell of the other, diagonals included, having been further apart. They exchange headings |
| send | target fish ID, value | Queue mailbox value |
| recv | none | Pop oldest mailbox value onto stack or block until one arrives |
| paint | paint,x,y | Same as p |
| erase | x,y | Queue white paint, preserve glyph/action |
| hue | x,y,delta | Rotate anchored body's hues modulo six |
| invert | x,y | Replace each level L by 2−L in target body |
| move, clone | x,y,dx,dy | Translate target body, or make a copy |
| turn | x,y,quarterTurns | Rotate target body clockwise around bounding top-left, normalising output bounds |
| mirror | x,y,literal axis | x reverses columns, y reverses rows |
| grow, shrink | x,y | One layer of four-neighbour dilation or erosion |
| die | none | Same as @ |

Where x,y identify a body they must resolve to a chromatic cell. Event IDs are positive uint32 in files and positive VM integers when computed. Invalid targets are explicit faults. For sample, an absent/dead voice reads zero with a trace warning. Mono is (L+R)/2. Peak is max absolute mono and rms is sqrt(mean(mono²)) over the preceding complete interval. Initial meters are zero. Convert to fixed by multiplying by 65536, truncating and saturating. Use these same quantised readings for until.

**Text form.** `say.hpp` reads and writes an action as an expression: `(op arg ...)`, outer brackets optional. An integer is itself, `n/d` a ratio, `pop` and `fish` those operands, a geometry key or `(geo key)` a geo operand, `(reg n)` a register, `(fixed n)` a raw fixed value. The first argument of bind and play may be an instrument name, quoted if it has spaces, compared without case. The file form is unchanged. The editor finds an identical action or adds one.

**Dials.** In an instrument expression `(dial name value low high)` parses as the number `value`, with no node of its own. The graph records the name and range. A lane on that number takes its name and range from the dial. The editor adds a lane for a dial that has none.

## 7. Clock and ordering

Use absolute sample frames. Control boundaries fall at multiples of 64 independent of device callback size. One local unit lasts

    sampleRate × 60 × durationMultiplier / (BPM × unitsPerQuarter)

frames. BPM is an integer 1–999, unitsPerQuarter 1–960, sample rate 8,000–192,000. Multiplier range 1/1024–1024. Wait operands are positive and at most 1,000,000 units. Travel cost zero disables automatic sleep.

Compute a checked rational duration by cancelling factors before multiplication. Convert to whole frames plus an unsigned 32-bit fractional remainder, rounding down using integer long division of the remainder for 32 steps. Add with carry to the fish's previous ideal Due. Dispatch at floor(Due). For a duration below one frame advance by one whole frame and warn. On external unblock or yield reset Due to the wake frame with zero fraction. A tempo edit affects newly issued waits only. Reject overflow. At 48 kHz, 120 BPM and four units per quarter, one unit is 6,000 frames. For three waits of 1/7 unit the dispatch frames are 857, 1714 and 2571.

**Render interval [start,end).** A callback or file chunk may split anywhere.

1. At frame t publish meters for [t−64,t) if t is a positive control boundary. Apply due validated editor commands ordered by command serial. Wake eligible blocked fish.
2. Gather fish due at t in ascending ID. Each runs through zero-time instructions until sleep, block, fault or death, reading the same immutable grid and previous meters. Stacks, headings and registers are private and update immediately. Record ordered voice events, writes, messages and births.
3. Commit side effects using §8. Schedule new runnable continuations from communication, edits and births at t+1 at the earliest. No second zero-time round at t.
4. Apply voice events for t in issue order before processing sample t. Multiple triggers on one voice at t coalesce to one impulse with the final gate state. A later rebind clears earlier impulses for that voice.
5. Render up to the earliest next due frame, command, control boundary or end. Accumulate meters. Repeat. An event exactly at end belongs to the next chunk.

Use an indexed due queue or bounded array scan. Never derive timing from UI repaint, wall-clock sleeps or audio block count. Limit each fish to 4,096 credits per dispatch and the engine to 65,536 credits per frame. On a fish limit suspend that fish and release its gate. On global limit suspend remaining due fish and report IDs. Commit completed operations only. Explicit resume retries an unexecuted phase with a fresh budget. Distinguish pause, which freezes logical time, from stop, which resets all runtime state to the authored document.

## 8. Concurrent effects

- **Birth.** Parent continues. Child copies stack, registers, instrument ID, entry geometry and multiplier. It gets a fresh stream, empty voice state, empty mailbox and zero visits. Start at departure from the parent's cell at t+1. Never execute the spawning glyph again on birth. Reserve capacity in issue order. On overflow report a failed spawn and continue the parent.
- **Rendezvous.** At & block with a nonempty stack. Pair waiting fish at the same grid coordinate in ascending ID at commit. Swap top values and resume following the glyph at t+1. An odd fish remains waiting. Crossing an edge in opposite directions has no effect.
- **Mail.** Capacity 64 values per fish. Deliver in ascending (sender ID, instruction ordinal). Drop newest overflow with a visible warning. A blocked receiver consumes the first available value once before continuing. Signal wakes all registered matching waiters at commit, including those arriving in the same frame. Signals have no stored history.
- **Writes.** Resolve each action into a single atomic patch against the snapshot. Sort by ascending (fish ID, ordinal). For overlapping patches prioritise the later one by scanning in reverse and rejecting an entire earlier patch if it overlaps any accepted patch. Report conflicts. Validate the combined candidate, including anchor uniqueness and occupied cells. If invalid reject the entire grid transaction and keep running with a diagnostic. No partial body moves.
- **Transforms.** Operate on paint only. A move clears old paint then writes the destination from a temporary copy. Clone keeps source. Only white or the original moving footprint can be overwritten, with clone destinations restricted to white. Transforms never wrap. Reject out-of-bounds destinations. Grow adds all in-bounds white edge neighbours. Shrink removes cells with any exposed side. A disappeared unanchored body is valid. Anchor coordinates, glyphs, actions and fish remain physically fixed. Use an explicit editor selection move for relocating all layers together.
- **Cost.** Charge one extra credit per 16 source or destination cells examined, rounded up per operation. Use cached body lists. Reserve credits and patch capacity before writing. Bound the transaction to 262,144 distinct modified cells. Record either acceptance or the cause of rejection.

A running grid is a working copy. Save writes the authored document. Provide Capture Current Grid as a separate undoable editor operation. It captures paint and authored bindings, never transient stacks, voices or generated fish.

## 9. Instruments and expression syntax

An instrument is a rooted ordered tree with explicit node IDs. UI nesting is a layout of this tree. An optional anchor [x,y] associates the root with a painted body for Bind. At most one anchored instrument per component. The same definition can be selected anywhere by ID. The inspector highlights both the anchor and the active fish geometry. Geometry leaves default to the fish's current entry snapshot. Use anchored leaves for properties of a fixed body.

Canonical text for an instrument is an S-expression. Use UTF-8, ASCII identifiers and invariant decimal point. No evaluation of arbitrary code. Whitespace separates tokens. A semicolon introduces a comment to end of line. The text view preserves IDs on explicit round trip.

```ebnf
expression = number | ratio | "(" operator [ "@" positiveInt ] { argument } ")" ;
argument   = expression | identifier ;
identifier = letter { letter | digit | "_" } ;
ratio      = signedInt "/" positiveInt ;
number     = signedInt [ "." digit { digit } ] ;
signedInt  = [ "-" ] digit { digit } ;
positiveInt = nonzeroDigit { digit } ;
```

An identifier argument is legal only in a named field such as (geo depth). In printed text omit whitespace between operator and @, as in (out@1 0). Operator IDs must be unique within the instrument. Allocate missing IDs in preorder above the highest existing ID. Serialise every call with its ID. Numeric leaves have no identity. Reject duplicate explicit IDs, extra tokens, invalid arity and nonfinite values. Include byte offset, line, column and offending form. Print using a shortest round-tripping decimal representation expanded without exponent notation. Limit source length per instrument to 64 KiB. Check depth while parsing.

### Expression forms

| Form | Semantics |
|---|---|
| (geo field) | Last chromatic entry geometry of this fish |
| (anchor x y field) | Read a,w,h,p,o,n of an explicit coordinate's body. Missing paint reads zero and displays a warning |
| (reg key) | Local register converted to floating point |
| (gate), (trig) | Sustained gate and one-sample impulse |
| (meter id channel) | Quantised previous interval value as float, same convention as sample |
| (add x y), (sub x y), (mul x y), (div x y) | Samplewise arithmetic. A denominator with magnitude below 1e−12 produces zero and increments a counter |
| (mix x y ...) | Left-to-right sum of 2–16 inputs |
| (out x), (left x), (right x), (stereo l r) | Root-only routing to both, left, right or independent channels |
| (tap id) | Reference another non-root call result in this instrument, one evaluation per sample |
| (feed id) | Read that call's previous sample, initially zero. May refer to an ancestor |

Keys, coordinates and reference IDs in these forms are literal integers. Every non-root node is mono. Resolve references after parsing. Topologically sort child and tap dependencies with ID tie-breaks. Exclude feed edges from this sort. Reject instantaneous cycles with an ID path. Commit all feed histories together after evaluating the sample. Constant-fold pure arithmetic after validation. Never duplicate evaluation of a stateful node.

### DSP reference behaviour

All inputs may vary per sample unless specified literal. Define Fs as sample rate, dt as 1/Fs, clamp times to [0,60] seconds except delay lines. Oscillator phase starts at 0, emits before increment, then wraps into [0,1). Clamp frequency to [−0.49Fs,0.49Fs]. The reference pulse is intentionally discontinuous. Keep any later band-limited variant a distinct operator.

| Operator | Reference algorithm |
|---|---|
| wave(hz) | sin(2π phase), increment hz/Fs |
| pulse(hz,width) | +1 below width, −1 otherwise. Clamp width to [0,1] |
| noise() | Next unsigned random word divided by 2³¹, minus one |
| dust(rate) | One if next word divided by 2³² is below clamp(rate/Fs,0,1), else zero |
| walk(clock,step) | On rising edge add abs(step) times fresh bipolar noise to state, clamp to [−1,1], hold otherwise |
| clip(x,limit) | Clamp symmetrically to ±abs(limit) |
| fold(x,limit) | L=abs(limit). If L=0 return 0. Otherwise L−abs(floorMod(x+L,4L)−2L), using real floor modulus |
| leak(x,c) | y=x+clamp(c,−0.99999,0.99999)×previous y |
| hold(x,clock) | Capture x on rising edge and hold |
| slew(x,up,down) | Move previous y toward x by at most dt/up rising or dt/down falling. Zero time snaps |
| env(g,attack,release) | Target 1 if g>0 else 0. Apply slew to target using attack and release seconds |
| res(x,hz,r) | y=(1−R)x+2R cos(2πhz/Fs)y1−R²y2. R=clamp(r,0,0.9999), y1,y2 are prior outputs |
| delay(x,seconds,maxSeconds) | Read delayed x before writing x. Linear interpolation, clamp delay to [1,ceil(maxSeconds×Fs)] samples |
| comb(x,seconds,feedback,maxSeconds) | Read delayed value z as for delay. Write x+clamp(feedback,−0.999,0.999)×z and output z |

Here f(x,y) denotes the file expression (f x y). A rising edge means previous input ≤0 and current input >0. All histories start at zero. maxSeconds is a positive literal up to 10. Allocate ceil(maxSeconds×Fs)+2 floats per line. Count state, scratch buffers and transition copies against the arena. Handle zero, subnormal and nonfinite values explicitly. Reset a nonfinite node to zero, clear its history and issue a rate-limited diagnostic.

**Voice lifetime.** Initial gate is low. A bound voice starts processing on first trigger. Triggering again retains oscillator phase. (trig) exposes retriggers to expressions. Release lowers gate, allowing tails and free-running graphs. Death and suspension fade the complete voice over 64 frames then reclaim it. On changing a sounding instrument, fade the old voice out and the new voice in over 64 frames, preserving gate. For repeated changes in one frame activate only the last definition. Retain at most one retiring voice per fish, reclaiming the oldest on overlap. Never infer a second envelope. Explain in the editor that a graph ignoring gate may continue after release. Panic unconditionally silences everything.

**Mix.** Meter per-voice outputs before master gain. Sum voices in ID order with double accumulators. Apply master gain default 0.125 and clamp each stereo channel to [−1,1]. Count clipped frames. Provide an output mute and peak indicators. No device output until explicit Play.

Fade conventions use weights (k+1)/N for incoming and 1−(k+1)/N for outgoing on zero-based frames k=0…N−1. On death retain the retiring voice independently until the fade ends.

## 10. Engine boundaries and real-time behaviour

The renderer is the sole writer of runtime state. The GUI owns editable source. They exchange validated commands and immutable inspection snapshots. Never let a Component point into mutable VM storage.

```cpp
struct Stereo { float left, right; };
class Engine {
public:
    Result prepare(const CompiledProject&, const RenderConfig&);
    Result schedule(const Command&); // renderer thread, before target frame
    void render(std::span<Stereo> destination);
    Inspection inspect() const;      // renderer thread only
    void reset();
};
```

Result, Command and Inspection are project types. The same render call drives offline files, tests and the desktop worker. Keep absolute engine time separate from the device read cursor.

- Device callback reads an SPSC ring of pre-rendered stereo frames, clears unused output channels and zero-fills missing frames. No allocation, destruction of owned graphs, locks, waits, logging, file access, UI calls or interpreter work. Use acquire/release publication and a lock-free underrun counter.
- Default ring capacity is the next power of two at least max(4096,8 × negotiated maximum callback frames). Target fill is two callback blocks rounded up to 64. Prefill before starting. Report buffered frames and milliseconds. On underrun advance the read cursor by frames actually obtained. Musical time resumes from the next valid frame.
- Worker limits each render call to 64 frames. It polls a bounded command queue between spans. Timestamp GUI events at the next unrendered control boundary and record the actual frame. Offline replay consumes those recorded frames. Late external commands move to the next available boundary and carry a late flag.
- Use a separate compiler thread for authored graph changes. Build and validate a candidate, prepare resources, then swap at a control boundary if the base revision still matches. Preserve matching node state by (fish ID,instrument ID,node ID,operator,compatible state layout). Reset incompatible nodes. Crossfade graph replacements over 128 frames. Return old allocations off the callback. A rejected edit leaves the last valid audio running.
- VM paint transactions take effect before the next scheduled arrival. Use bounded preallocated scratch for geometry changes. Publish trace snapshots at most 30 Hz. If inspection fills its queue, drop stale display snapshots and count them. Never drop engine commands silently.
- Pause stops consuming queued content and outputs silence. Resume continues the same FIFO. Stop flushes through an acknowledged transport generation change, then resets. Panic sets a callback-visible atomic mute immediately, invalidates queued frames and clears voices, waits and pending commands. Require explicit restart. Device format changes stop, reprepare and reset with visible notice.
- In the desktop UI distinguish the rendered head from the audible head. Tag positions and traces by sample frame. Display the latest snapshot at or before the consumed frame where available.

## 11. File contract

Use .shoal, UTF-8 JSON, schema version 1. Require schema, version, grid, instruments and fish. Optional settings and actions use defaults below. Reject duplicate keys, unknown fields outside extensions, unknown enum names, invalid references, duplicate IDs, non-integer integer fields, out-of-bounds starts and black starts. Limit input to 16 MiB. Validate into a temporary document before replacing current state. Return structured problems with JSON pointers. Ship a JSON Schema draft 2020-12 file plus semantic checks for geometry and references.

| Field | Format |
|---|---|
| schema, version | "shoal", 1 |
| settings | seed uint32 default 1, bpm 120, unitsPerQuarter 4, masterGain 0.125 in [0,1], arithmetic "checked" or "i8", travel [0,1] |
| grid | width, height, wrapX and wrapY default true, cells array |
| grid.cells | Sparse tuples [x,y,paint,glyph,actionId,values?]. values holds up to eight levels from 0 to 64. The first, when not zero, is the height (geo h) reads from that arrival on. The rest are lane slots. One printable supported ASCII character or space. Missing cells are white with space and action 0. Duplicate positions invalid |
| actions | Array of {id,op,args}, default empty |
| instruments | Array of {id,name,expr,anchor?,patch?,lanes?}. Name is UTF-8 up to 128 bytes. expr is §9 text. anchor is [x,y]. patch is [x,y], the top-left cell where the sound is shown. Its layout is derived from expr. A third value of 1 shows one operator per cell. Larger values limit its rows, and it continues in further columns. lanes is an array of {op,arg,y,height,paint,low,high,slot?}. With slot 1 to 7 the level is that value of the square the fish is on, wherever it is, instead of painted cells, and y only records a home row. When a fish bound to the instrument arrives in column x, before the glyph, the run of painted cells up from (x,y), at most height, maps linearly from low (one cell) to high (all) and sets argument arg of operator op in that fish's voice. No paint leaves it unchanged. The optional name says what the lane does. Arrival on ! or a trigger action applies at once, otherwise it glides over about 4 ms |
| fish | Array of {id,x,y,dir,instrument?,rate?,stack?,registers?,drift?,wake?}. wake needs drift. On each play action such a fish exchanges the stated lane values of the square with those it took from the last square it played for that instrument, after the square has been read. The changes live in the running grid only. A fish with drift true has no instrument. It ignores glyphs, paint boundaries and every action except play and heading, and leaves edges and black at the angle it met them, or one sixteenth of a turn aside when head-on. dir is E,SE,S,SW,W,NW,N,NE or [across,down] in cells for any other angle. Instrument 0 or absent means unbound. rate defaults [1,1] |
| stack, registers | Stack array bottom first. Registers array of [key,value] with unique keys. Values are integers, {"ratio":[n,d]} or {"fixedRaw":signedInt32} |
| extensions | Optional object preserved verbatim as JSON data |

Durations in settings and fish are [numerator,denominator]. Require positive denominator, reduce on save. Render sample rate is a runtime choice. For canonical output sort object keys lexically, ID lists numerically, cells row-major and registers by key. Omit fully default cells. Emit all settings defaults and explicit operator IDs. Use two spaces, LF and final newline. Save via a temporary sibling and atomic replacement. Failure preserves the old file and dirty indicator. Reject newer versions without rewriting them. Comments in expression text are editor trivia and may be removed by canonical formatting. Retain original text until an explicit format or structural edit.

## 12. CLI and diagnostics

```sh
shoal_cli validate project.shoal --json
shoal_cli inspect project.shoal --body 2 1
shoal_cli trace project.shoal --frames 12001 --rate 48000 --jsonl
shoal_cli render project.shoal --frames 48000 --rate 48000 --out test.wav
shoal_cli canonicalize project.shoal --out canonical.shoal
```

For geometry inspection report a,w,h,p,o,n and first cell or an explicit neutral result. Provide --chunk N for render and trace tests, default 256. Validate positive frame count, sample rate and chunk. Use stereo little-endian IEEE float32 WAV, exactly requested frames, no implicit tail. Reject RIFF size overflow before writing. Require --force for replacing output. stdout contains only requested results, stderr human diagnostics. Exit codes 0 success, 2 command usage, 3 invalid source, 4 runtime suspension, 5 I/O error. A blocked fish alone is a valid state. Trace can run silently without an open audio device. It must still compute signal-dependent branches.

Trace JSONL records include frame, ordinal, fish, x, y, dir, phase, op, stackBefore, stackAfter, status, gridRevision and optional details. Use deterministic ascending global ordinal per frame. Include individual boundary, glyph, action, wake, mutation, bind and fault records. Support --fish ID and --events-only. Stream CLI traces. Keep only bounded histories in the GUI.

Use stable codes including E_SCHEMA, E_PAINT, E_ANCHOR, E_ARITY, E_CYCLE, E_STACK, E_TYPE, E_DIV_ZERO, E_RANGE, E_BUDGET, E_VOICE, E_MEMORY, E_IO, W_CONFLICT, W_LATE and W_UNDERRUN. Every diagnostic includes a location when available and one practical correction.

## 13. Desktop editor

One resizable window. At 1440 × 900 use a 48 px transport strip, 48 px tool rail, flexible canvas, 288 px inspector and 28 px status strip. Below 1,050 px collapse the inspector into a toggleable overlay. Use a white canvas, black sans-serif labels, aligned numeric columns, sharp corners and flat fills. Maintain square cells. At low zoom hide glyphs first, then grid lines. Never resample source colours when zooming.

**New document.** Empty 64 × 64 grid, one unbound east-facing fish at (0,0), stopped. Show the no-wait warning before running such a grid. Include Open Fixture for each §15 example. Remember window and audio settings separately from the project.

| Mode | Required interaction |
|---|---|
| Draw | Pencil, rectangle, connected fill, erase, eyedropper, select, move, copy, rotate, mirror. Preview affected area, perimeter and neighbours |
| Write | Select glyph or named action. Show actual incoming and outgoing operations for each adjacent colour. Preview stack effects |
| Nest | Inset rectangles in argument order. Drag a subtree to a labelled slot. Preview insertion, replacement or invalid arity. Provide equivalent keyboard actions |
| Perform | Place, remove and redirect fish. Set start stack, multiplier and instrument. Distinguish authored starts from moving fish |
| Inspect | Show body properties, incoming direction, selected fish, stack top, registers, waiting reason, gate, meter, frame and next wake |
| Trace | Filter by fish, scrub bounded history, highlight source and destination and display the computed delta and reason for each change |

**Graphical/text correspondence.** In Nest mode opening an anchor shows its root in an inset view. A split layout shows exact expression text. Selecting a node highlights the matching character span and rectangle. Dropping a subtree changes ordered children, preserving IDs. Reject a descendant becoming its own ancestor. Replacing an occupied slot needs an explicit swap or replace action. Dropping a painted body into a numeric slot offers a live anchor property or a copied constant. Resizing that paint subsequently changes live properties only. Editing an expression creates a candidate. Apply commits one undo transaction and recompiles. Escape discards the candidate. No invisible rebuilding of paint from text.

**Live edits.** Group a brush drag into one undoable command with before and after data. During playback apply the authored diff to the runtime snapshot at its assigned frame. Preserve unrelated runtime edits. Reject invalid merged results without changing either document. Provide undo and redo, dirty state, Save As, recent files and unsaved-change protection. Runtime trace events never fill the undo stack. Pause for dimension changes and restart after confirmation of runtime reset.

**Stepping.** In stopped debug mode use a private engine with an empty FIFO. Instruction step runs one atomic phase including its stack effect, exposing pending effects until timestamp commit. Event step completes the current timestamp and renders intervening frames up to the next due dispatch. If only blocked fish remain, advance one control interval and display why. Never let a step hang. Mark debug cursor separately from audible playback. Starting from a debug position resumes exactly that state.

### Controls and access

| Input | Behaviour |
|---|---|
| Space / Shift+Space | Play or pause / stop |
| Return / Shift+Return | Instruction / event step |
| 1–6, [ and ] | Hue and brightness |
| Arrow keys | Move keyboard cursor. In direction tool set heading |
| WASD, =, − | Pan and zoom around selection |
| F, R, M | Place fish, rotate selection, mirror selection |
| Tab, Escape | Enter selected expression in canvas navigation mode, return to parent |
| H, T | Toggle panels and trails |
| Cmd/Ctrl+Z, Cmd/Ctrl+Shift+Z | Undo and redo |
| Cmd/Ctrl+S, Cmd/Ctrl+O | Save and open |
| F12 | Panic across all focus contexts |

Provide a visible panic button, configurable shortcuts and a keyboard command palette. Scope single-key shortcuts away from text entry. Preserve standard focus traversal outside canvas navigation. Support click-select then click-place for every drag operation, keyboard rectangle endpoints and numeric coordinate entry. Use a roving canvas focus with accessible descriptions of coordinates, colour name, level, glyph, body properties and fish. Provide indexed monochrome mode with hue digits and distinct level patterns. Keep glyphs legible independently of hue. Offer reduced motion, disabled trails and selectable UI scale. Test keyboard-only creation and editing of fixture A.

## 14. Verification strategy

Use small deterministic CTest executables, semantic golden traces and property tests with logged seeds. Never generate expected values by calling the implementation under test.

| Area | Required cases |
|---|---|
| Palette | All 324 ordered chromatic pairs, all neutral endpoints, simultaneous hue rotation invariance, inverse delta pairs |
| Geometry | Ring, diagonal contact, checkerboard, seam, single-cell hole, nested components, 6 × 2 rectangle entered from all four directions |
| Movement | Both mirror tables, each branch, corner wraps, bridge over black, blocked retries, one-cell dimensions, no double charge on resume |
| Values | Negative modulus, 3/2 divided by 9/4 gives 2/3, overflow, fixed saturation, divide by zero, underflow, i8 127+1 gives −128 |
| Time | Fixtures below, operation at exclusive end, fractional carry, live tempo edit, zero-time loop, blocked sync and sample feedback |
| Concurrency | Reverse storage order of fish without changing output. Two writers, three participants at &, mailbox overflow, child birth, simultaneous gate events |
| Mutation | Atomic overlapping patches, collision with black, split and rejoin components, anchor invalidation, captured instruction survives edit |
| Graph | Text→tree→text identity after canonicalisation, invalid arity, duplicate IDs, tap cycle rejected, feed cycle accepted, shared oscillator evaluated once |
| DSP | Unit impulse delay at exactly one and 1.5 samples, constant input, zero-time slew, reset, deterministic noise, extreme parameters, finite output |
| Transport | Pause/resume, panic with a full ring, underrun, sample-rate switch, callback sizes 1, 17, 63, 64, 127, 256, 511 and 1024 |
| Persistence | Malformed JSON, duplicate fields, bad IDs, unsupported versions, interrupted save, Unicode names, canonical byte stability |
| Desktop | Resize, high DPI, monochrome, keyboard-only workflow, undo after live edit, inspector accuracy, safe close while playing |

Run ASan and UBSan on headless tests and TSan separately on worker/queue stress tests where available. Add an allocation guard around the device callback. Fuzz file and expression parsers under explicit input limits. Compare exact semantic traces across chunk sizes, excluding diagnostic wall-clock metadata. Compare same-build audio bitwise across chunk sizes. For portable elementary tests use absolute tolerance 1e−6, with separately documented tolerances for long feedback paths.

Benchmark in Release on a named machine. Record compiler, device, sample rate, buffer size, worst and p99 render time, queue fill, memory peak, CPU and underruns. A baseline 10-minute run with 16 independent simple voices at 48 kHz and 256-frame callbacks should have zero underruns after prefill. Measure mutation-heavy workloads separately. The 256-fish capacity is a correctness limit, not a performance guarantee.

## 15. Executable conformance fixtures

Extract each JSON block verbatim to tests/fixtures under the indicated filename. These are headless machine tests. Fixture C uses a tiny constant to test metering without an oscillator. Do not enable a device for CI.

### A. geometry.shoal

```json
{
  "schema": "shoal",
  "version": 1,
  "grid": {
    "width": 5, "height": 1, "wrapX": false, "wrapY": false,
    "cells": [
      [0,0,8," ",0], [1,0,8," ",0], [2,0,9," ",0],
      [3,0,15,":",0], [4,0,0,"@",0]
    ]
  },
  "instruments": [],
  "fish": [{"id":1,"x":0,"y":0,"dir":"E"}]
}
```

At frame 0, the two red cells constitute one body with perimeter 6. Crossing 8→9 pushes 2. Crossing 9→15 waits one unit before executing the colon. At frame 5999 the fish sleeps at (3,0) with [2]. At frame 6000 duplicate produces [2,2], then @ terminates at (4,0). Preserve the terminal trace even after reclaiming the fish.

### B. snapshot.shoal

```json
{
  "schema": "shoal",
  "version": 1,
  "grid": {
    "width": 3, "height": 3, "wrapX": false, "wrapY": false,
    "cells": [
      [0,0,0,"p",0], [1,0,0,"@",0],
      [0,1,0,"p",0], [1,1,0,"@",0],
      [0,2,0,"g",0], [1,2,0,"@",0]
    ]
  },
  "instruments": [],
  "fish": [
    {"id":3,"x":0,"y":2,"dir":"E","stack":[2,2]},
    {"id":2,"x":0,"y":1,"dir":"E","stack":[12,2,2]},
    {"id":1,"x":0,"y":0,"dir":"E","stack":[8,2,2]}
  ]
}
```

All three terminate at frame 0. Fish 3 reads white and ends with [0]. At commit fish 2 wins, leaving paint 12 at (2,2). Report one W_CONFLICT for fish 1. Reordering the fish array changes nothing.

### C. feedback.shoal

```json
{
  "schema": "shoal",
  "version": 1,
  "grid": {
    "width": 5, "height": 1, "wrapX": false, "wrapY": false,
    "cells": [
      [0,0,0,"!",0], [1,0,0,"~",1], [2,0,0,"~",0],
      [3,0,0,"@",0]
    ]
  },
  "actions": [{"id":1,"op":"yield","args":[]}],
  "instruments": [{"id":1,"name":"Meter test","expr":"(out@1 0.015625)"}],
  "fish": [{"id":1,"x":0,"y":0,"dir":"E","instrument":1}]
}
```

First sample instruction at frame 0 reads raw fixed zero. The action sleeps until frame 64. The second sample reads raw fixed 1024 from frames 0–63. Terminal stack contains two fixed values in that order. Before the fade the post-master output is 0.001953125 on each channel. End the test at 65 frames. Results are invariant under chunk sizes 1, 17 and 65.

### D. orientation.shoal

```json
{
  "schema": "shoal",
  "version": 1,
  "grid": {
    "width": 3, "height": 2,
    "cells": [
      [0,0,10," ",1], [1,0,10,"@",0], [2,0,10," ",1],
      [0,1,10," ",0], [1,1,10," ",0], [2,1,10,"@",0]
    ]
  },
  "actions": [{"id":1,"op":"push","args":[{"geo":"depth"}]}],
  "instruments": [],
  "fish": [
    {"id":1,"x":0,"y":0,"dir":"E"},
    {"id":2,"x":2,"y":0,"dir":"S"}
  ]
}
```

Both travel through the same six-cell body. Fish 1 terminates with [3], fish 2 with [2]. Change depth to span and the values exchange. Change to a and both produce [6].

## 16. Milestones and completion gates

Complete these as narrow, reviewable changes. Preserve a passing headless build throughout. Add tests alongside the implementation in each milestone.

| Step | Deliverable | Gate |
|---|---|---|
| M0 | Build targets, presets, CI, dependency pins, test runner, status log | Clean headless build, CTest smoke test, useful missing-dependency message |
| M1 | Document types, loader, canonical writer, geometry and palette | All fixtures load, round trip and validate. Ring and palette tests pass |
| M2 | Single-fish VM, value types, glyphs, actions, frame clock, trace CLI | A and D pass exactly. Infinite loop suspends. Unsupported operations fail explicitly |
| M3 | Multi-fish scheduler, snapshots, mailbox, birth, edits and transformations | B passes. Recorded mutations replay identically. Costs and conflicts are visible |
| M4 | Instrument parser, typed graph, reference DSP, meters, WAV renderer | C passes. Every operator has a unit test. Invalid cycles rejected |
| M5 | Desktop transport, device FIFO, meter display, panic, offline parity | Allocation guard passes, stop/reset reproducible, sample-rate changes safe |
| M6 | Canvas, drawing, glyphs, inspector, keyboard, stepping, saving | Recreate A and D without editing JSON. Save/reopen gives matching traces |
| M7 | Nested graphical editing, text synchronisation, live edits and graph swaps | Change a nested operand in either view, undo and repeat while running. Invalid edit retains previous graph |
| M8 | Packaging, accessibility, stress, performance, documentation | Run full §14 matrix. Package tested platforms and identify unverified ones |

**Deliverables in the new repository.** CMake project, source, dependency notices, JSON Schema, four fixtures, automated tests, CLI reference, language reference, keyboard guide, architecture notes, benchmark procedure and results, platform packaging instructions and a status file. The macOS deliverable is a standalone .app and the Windows deliverable a standalone .exe plus any required runtime files. Report signing and notarisation status accurately.

**Definition of done.** No placeholder buttons, hard-coded fixture answers, parallel mock VM, hidden time increments or swallowed parser errors. A clean checkout must reproduce documented builds with the declared dependencies. A release report must distinguish tested behaviour, known failures and deferred extensions.

## 17. Extension plan beyond revision 1

These features from the broader design intentionally require a later file revision. Preserve the necessary seams in the initial architecture. Do not advertise them in the first release.

1. **Executable nested grids.** Replace root grid with an ID-indexed collection and explicit portal actions. A call pushes grid, return phase, coordinate, heading and multiplier. Enter a named start point with the same stack and clock. Return restores the saved context while retaining stack changes and elapsed time. Limit depth to 16. Spawn-in-grid inherits values by copy. Test recursive portals against both depth and instruction budgets.
2. **Structural mutation.** Add splitBody by cutting a specified row or column, fuse by painting an explicit connecting path and nest by moving a subtree into a named argument slot. Validate topology and graph arity atomically. Introduce stable user-defined body references before adding mobile anchors.
3. **Collective behaviour.** Implement split, copy, join, follow, avoid and merge through explicit actions. Define bounded route histories, end-of-life notifications and deterministic ownership of merged state. Do not make ordinary crossings interact implicitly.
4. **Additional numerical backends.** Add a fixed-point DSP profile with separate conformance tests and explicit scaling, saturation and overflow rules. Keep the same source language and name the backend in render metadata.
5. **Interoperability.** Explore a restricted Shlisp exporter only after defining a verified operator and numeric mapping. Reject unsupported graphs. Do not label generic Shoal expressions as valid device programs.

## 18. Reference lineage

- [Befunge-93 specification](https://github.com/catseye/Befunge-93/blob/master/doc/Befunge-93.markdown) for directional execution, stack manipulation and writable source.
- [Piet](https://esolangs.org/wiki/Piet) for colour differences and region sizes. Shoal uses its own instruction matrix and cell traversal.
- [shbobo repository overview](https://github.com/pblasser/shbobo/blob/652fa52ce0e46e027d601f3a3ad5d82889b6f8d6/README.md) for the roles of Fish and Shlisp.
- [Fish Atom.h](https://github.com/pblasser/shbobo/blob/652fa52ce0e46e027d601f3a3ad5d82889b6f8d6/sorce/fish/Atom.h) and [Recipe.h](https://github.com/pblasser/shbobo/blob/652fa52ce0e46e027d601f3a3ad5d82889b6f8d6/sorce/fish/Recipe.h) for manipulable components and nested child structure.
- [Shlisp example](https://github.com/pblasser/shbobo/blob/652fa52ce0e46e027d601f3a3ad5d82889b6f8d6/examp/shnth/beachlanterns.txt) for the compact nested expression style.

Implement Shoal independently. The reference projects provide design context. No reference source, artwork, firmware or hardware dependency is required.
