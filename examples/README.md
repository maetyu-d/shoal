# Crosscurrent

Open Crosscurrent.shoal in Shoal and press Space. The demo build also includes File → Demo Crosscurrent. Use T for trails. Keep playback volume low.

1. The upper fish crosses red into cyan. That hue change raises the gate on Shoal's 440 Hz test probe. The small square at (14,2) releases it.
2. The lower fish reads the upper voice's previous complete 64-frame RMS measurement at (11,8). The underscore above it branches on zero. Sound sends it left around the yellow loop, silence sends it right around the blue loop.
3. Each branch paints the indicator at (11,5). The lower fish moves at two thirds of the upper fish's speed, so it samples a different part of the gate cycle on each lap.

**Try it** — Click Trace, enter 2, and Apply. Watch for sample, underscore and paint. Use Mute to silence output without stopping the signal that controls the fish. Choose Stop to reset the indicator. To change the experiment, right-click (7,2), choose Nest, select the 440 leaf, replace it with 0 and Apply. With a fresh start the lower fish always takes the blue route. Undo restores the probe.

# Spring Tide

A piece in A minor at 120 bpm with twelve parts and no timeline. Choose **File → Demo Spring Tide** or launch with `--song`.

Arrangement, notes and sound share one 44 x 40 field. Each part is a loop of notes, 2 to 4 bars round, and it owns every square it encloses: that inside is its sound. The four drum loops sit inside other loops, so a fish there plays both. Four fish drift across everything. A part plays while fish visit it, the square under a fish sets its filter, FM, echo and so on, and the melody turns the fish.

* **To change a melody or a sound**, see [Loops and fields](../docs/Keyboard.md#loops-and-fields).
* **To change the arrangement**, stop, choose **Fish** and aim a drifting fish elsewhere.
* **The fish leave wakes**, so the sound inside each loop shifts as the piece goes on. When two fish meet they trade headings and the crash plays.
* **To add a part of your own**, see [A new part in one step](../docs/Keyboard.md#a-new-part-in-one-step).

The same start always gives the same performance.

**SpringTideRows.shoal** is the earlier, fixed 64-bar song with a row per part and a bar-by-bar arrangement above. **SpringTideBands.shoal** is that song spread out, with separate rows for notes, lanes and sounds. Both are in the File menu.

# Acid Breaks

Squelching acid lines over fast chopped breakbeats, at 152 bpm on a 44 x 24 field. Choose **File → Demo Acid Breaks** or launch with `--acid`.

* **Two acid lines** fill the top half. Each is a loop of sixteenth notes through a resonant filter, with lanes for squelch and decay round the loop and resonance, cutoff and drive inside it. Pitch glides from note to note.
* **Two breaks sit inside them.** A break is one sound holding a whole kit, and the height of each note chooses the drum: 1 kick, 2 snare, 3 hat, 4 kick and hat, 5 ghost snare, 6 open hat, 7 kick and snare, 8 rim. Redrawing the heights re-chops the break.
* **A roll and a crash** sit inside too. The roll's speed lane sweeps it from sixteenths up to a buzz.
* **A pad and bleeps** fill the lower half, for the quiet stretches.
* **Two drifting fish** arrange it. The piece starts with pad and bleeps, the first acid line comes in after about five bars, and the breaks follow. Stop, choose **Fish** and aim a fish elsewhere for a different arrangement.

The same start always gives the same performance.

# Crosswinds

Five fish cross one field of bars, each at its own angle. Choose **File → Demo Crosswinds** or launch with `--crosswinds`. Every bar plays its pitch when any fish touches it, so the angle decides the melody and rhythm. One swims straight, one diagonally, and the others at `[3, 1]`, `[-1, 3]` and `[-5, 2]`. The bass takes two units per step. The field wraps, so each course returns to its start after a different time.

Stop, choose **Fish**, then drag from a fish to aim it somewhere else.
