# Crosscurrent

Open Crosscurrent.shoal in Shoal and press Space. The demo build also includes File → Demo Crosscurrent. Use T for trails. Keep playback volume low.

1. The upper fish crosses red into cyan. That hue change raises the gate on Shoal's 440 Hz test probe. The small square at (14,2) releases it.
2. The lower fish reads the upper voice's previous complete 64-frame RMS measurement at (11,8). The underscore above it branches on zero. Sound sends it left around the yellow loop, silence sends it right around the blue loop.
3. Each branch paints the indicator at (11,5). The lower fish moves at two thirds of the upper fish's speed, so it samples a different part of the gate cycle on each lap.

**Try it** — Click Trace, enter 2, and Apply. Watch for sample, underscore and paint. Use Mute to silence output without stopping the signal that controls the fish. Choose Stop to reset the indicator. To change the experiment, right-click (7,2), choose Nest, select the 440 leaf, replace it with 0 and Apply. With a fresh start the lower fish always takes the blue route. Undo restores the probe.

# Spring Tide

A complete 64-bar piece in A minor at 120 bpm, about two minutes before it loops. Choose **File → Demo Spring Tide** or launch with `--song`. The grid is the sequencer. There are no hidden note lists except the arpeggio and shaker patterns.

* **Top rows: the timeline.** One row per part: kick, snare, hats, shaker, bass, pad, arp, lead A, lead B, pluck, crash, riser. One column is one bar. A slow fish walks each row and signals its part at the start of every four-bar phrase that is painted.
* **Lower lanes: the notes.** One column is one sixteenth. A fish waits at the left edge for its cue, then plays the lane. A bar's height picks the pitch from the instrument's scale or chord list, its length sets how long the note holds, and `!` marks each start.
* **To change a melody**, choose **Note** and drag. A bar's top changes its pitch, its right edge changes its length and its middle moves it. See [Editing notes](../docs/Keyboard.md#editing-notes).
* **To change the arrangement**, add or clear a signal action on column 0, 4, 8 and so on of a timeline row. The paint there is only a guide.
* **Right side and below: the sounds.** Every part's sound is on the grid. Scroll to zoom in and drag any number. See [Sounds on the grid](../docs/Keyboard.md#sounds-on-the-grid).
* **Three fish play the sounds.** They cross the bass, arp and shaker, stepping one number each and jumping back. Those numbers turn yellow.

A lane holds 61 of the 64 sixteenths. A jump then returns the fish for its next cue. The pad and bass duck when the kick plays, by reading its meter. Filters open over the song from eight-second sequences.

# Crosswinds

Five fish cross one field of bars, each at its own angle. Choose **File → Demo Crosswinds** or launch with `--crosswinds`. Every bar plays its pitch when any fish touches it, so the angle decides the melody and rhythm. One swims straight, one diagonally, and the others at `[3, 1]`, `[-1, 3]` and `[-5, 2]`. The bass takes two units per step. The field wraps, so each course returns to its start after a different time.

Stop, choose **Fish**, then drag from a fish to aim it somewhere else.
