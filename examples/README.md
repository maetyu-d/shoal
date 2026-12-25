# Learn, step by step

Eight pieces, each adding one idea to the one before, ending in a full song. Choose **Examples → Learn, Step by Step**, or launch with `--learn 1` to `--learn 8`. Press **Space** to play and stop. Undo restores anything you change.

1. **[One note](Learn1OneNote.shoal).** The arrow is a fish. It swims round 16 squares, one bar, and the coloured squares are a note. *Try it:* choose **Note** and make the note longer or shorter.
2. **[A melody](Learn2Melody.shoal).** Two bars of notes. The height of each one is its pitch. *Try it:* in **Note**, drag a note up or down.
3. **[A lane](Learn3Lane.shoal).** The same melody with a richer sound, and a second line round the loop that opens and closes its filter. *Try it:* in **Look**, drag along the squares to redraw the filter.
4. **[Inside the loop](Learn4Inside.shoal).** The squares inside a loop are its sound, here its level and echo. A loose fish now starts the melody by swimming inside, and sets the sound by where it is. When it leaves, the melody finishes its round and waits. *Try it:* drag across the inside to change what the fish finds.
5. **[A beat](Learn5Beat.shoal).** One sound can hold a whole drum kit. The note's height chooses the drum: 1 kick, 2 snare, 3 hat, 4 kick and hat, 5 quiet snare, 6 open hat, 7 kick and snare, 8 rim. *Try it:* move some heights to make your own pattern.
6. **[Loops in loops](Learn6Nested.shoal).** The beat sits inside a four-bar bass line. A fish in the outer part plays the bass alone, and a fish inside both plays both. *Try it:* stop, choose **Fish** and aim the loose fish elsewhere.
7. **[Fish that arrange](Learn7Wander.shoal).** Five parts and two loose fish, which decide what plays when. Their wakes carry sound settings from square to square, and when they meet the crash plays. *Try it:* watch the part list in the side panel to see what is playing and what starts next.
8. **[Acid Breaks](AcidBreaks.shoal).** A full song at 152 bpm that uses everything above: two acid lines with chopped breaks, a roll and a crash inside them, and a pad and bleeps below. It opens with pad and bleeps, and two loose fish bring in the rest. It plays on until you stop it. **File → Export Audio** saves as much of it as you like. More [about the piece](#acid-breaks) below.

# Crosscurrent

Open Crosscurrent.shoal in Shoal and press Space. The demo build also includes Examples → Earlier Pieces → Crosscurrent. Use T for trails. Keep playback volume low.

1. The upper fish crosses red into cyan. That hue change raises the gate on Shoal's 440 Hz test probe. The small square at (14,2) releases it.
2. The lower fish reads the upper voice's previous complete 64-frame RMS measurement at (11,8). The underscore above it branches on zero. Sound sends it left around the yellow loop, silence sends it right around the blue loop.
3. Each branch paints the indicator at (11,5). The lower fish moves at two thirds of the upper fish's speed, so it samples a different part of the gate cycle on each lap.

**Try it** — Click Trace, enter 2, and Apply. Watch for sample, underscore and paint. Use Mute to silence output without stopping the signal that controls the fish. Choose Stop to reset the indicator. To change the experiment, right-click (7,2), choose Nest, select the 440 leaf, replace it with 0 and Apply. With a fresh start the lower fish always takes the blue route. Undo restores the probe.

# Spring Tide

A piece in A minor at 120 bpm with twelve parts and no timeline. Choose **Examples → Spring Tide** or launch with `--song`.

Arrangement, notes and sound share one 44 x 40 field. Each part is a loop of notes, 2 to 4 bars round, and it owns every square it encloses: that inside is its sound. The four drum loops sit inside other loops, so a fish there plays both. Four fish drift across everything. A part plays while fish visit it, the square under a fish sets its filter, FM, echo and so on, and the melody turns the fish.

* **To change a melody or a sound**, see [Loops and fields](../docs/Keyboard.md#loops-and-fields).
* **To change the arrangement**, stop, choose **Fish** and aim a drifting fish elsewhere.
* **The fish leave wakes**, so the sound inside each loop shifts as the piece goes on. When two fish meet they trade headings and the crash plays.
* **To add a part of your own**, see [A new part in one step](../docs/Keyboard.md#a-new-part-in-one-step).

The same start always gives the same performance.

**SpringTideRows.shoal** is the earlier, fixed 64-bar song with a row per part and a bar-by-bar arrangement above. **SpringTideBands.shoal** is that song spread out, with separate rows for notes, lanes and sounds. Both are in the File menu.

# Acid Breaks

Squelching acid lines over fast chopped breakbeats, at 152 bpm on a 44 x 24 field. Choose **Examples → Acid Breaks** or launch with `--acid`.

* **Two acid lines** fill the top half. Each is a loop of sixteenth notes through a resonant filter, with lanes for squelch and decay round the loop and resonance, cutoff and drive inside it. Pitch glides from note to note.
* **Two breaks sit inside them.** A break is one sound holding a whole kit, and the height of each note chooses the drum: 1 kick, 2 snare, 3 hat, 4 kick and hat, 5 ghost snare, 6 open hat, 7 kick and snare, 8 rim. Redrawing the heights re-chops the break.
* **A roll and a crash** sit inside too. The roll's speed lane sweeps it from sixteenths up to a buzz.
* **A pad and bleeps** fill the lower half, for the quiet stretches.
* **Two drifting fish** arrange it. The piece starts with pad and bleeps, the first acid line comes in after about five bars, and the breaks follow. Stop, choose **Fish** and aim a fish elsewhere for a different arrangement.

The same start always gives the same performance.

# Lantern Reef

A spacious piece in D minor at 90 bpm over drums at 180, where death metal meets drum and bass. It is built from the sound pieces that work in everyday units. Choose **Examples → Lantern Reef** or launch with `--reef`. Choose a part and then **Nest** to see how its sound is made.

| Part | What to look at |
| --- | --- |
| Pad | Six `sawtooth` tones through `low`, then `chorus` and `reverb`. Its loop is the edge of the whole grid |
| Bass | `sawtooth` through `low` with an `adsr` opening the filter, then `drive` |
| Blast | A bar of blast beat, then a bar of double kick, through heavy `drive`. The kick is a falling tone with a click of `high` noise, and the cymbal is a clanging `fm` |
| Break | A chopped break with ghost snares and runs of double kick. The same kit, tuned rounder and cleaner |
| Bell | `fm` in a `reverb`, moved from side to side by `pan` |
| Arp | `pulse` through a ringing `low`, with echoes |
| Lead | `tri` with a little vibrato and `chorus` |
| Wind | Noise through a narrow `band` |
| Spark | `high` noise and a clanging `fm`. It plays after two fish meet |

Every tune is written as piano keys with `note`. Two drifting fish arrange it. It opens with pad, bell and wind. The bass arrives after about 13 seconds, the break follows it, and the blast beats cut in at about 37. The arp sits inside the bell loop.

Both drum loops sit side by side inside the bass loop, so a fish crossing the bass cuts from one to the other. Their own fish have a `rate` of a half, which makes them swim twice as fast as the rest. A note's height chooses the drum: 1 kick, 2 snare, 3 cymbal, 4 kick and cymbal, 5 snare and cymbal, 6 all three, 7 ghost snare, 8 kick and crash. Redraw the heights with **Note** to write your own beat.

The same start always gives the same performance.

# Drowned Radio

A slow-building dub track in F minor at 120 bpm. It is made around one recording: eight sung notes, themselves made in Shoal and stored inside the piece. Choose **Examples → Drowned Radio** or launch with `--radio`.

| Part | What to look at |
| --- | --- |
| Haze | Two `grains` pieces drifting slowly through the recording, so the song hangs in the air as a cloud. Its loop is the edge of the grid |
| Voice | The same recording through `sample`, where a note's height chooses which sung note plays. A copy an octave down comes from `shift` |
| Kick | `kick` through `tone`. Every note is a beat, with a few quiet ones between |
| Kit | `hat` and `snare`, evened out by `squash`. Heights: 1 hat, 2 open hat, 3 snare, 4 snare and hat, 5 ghost snare, 6 snare and open hat |
| Sub | A low `morph` that `duck`s under each kick |
| Chord | Four `morph` tones cut short by `fall`, with an `echo` of three quarters of a beat set by `beats` |
| Glass | `chime` and an octave below it, wandering between the speakers with `drift` |
| Siren | A sliding `morph` whose shape drifts by itself |

The Kit loop sits inside the Kick loop, and both sit inside the Sub loop. A fish swimming inwards brings in the bass, then the kick, then the drums, and takes them away again as it leaves. Three drifting fish arrange the piece. It opens with only the haze and the voice, and the kick drops out after about a minute before it returns.

Most of the parts also put some of their sound into one shared room with `send`.

# Chopped

A breakbeat kept inside the piece as a recorded sound and cut up by a loop of notes, over a sliding bass, at 180 bpm. Choose **Examples → Sounds → Chopped (Sound File)** or launch with `--chopped`.

The recording is two bars, eight beats, of Lantern Reef's own break. In the inner loop a note's height, 1 to 8, chooses which beat plays, and the note's length is how long the slice lasts. Choose **Note** and drag notes up and down to re-chop it. The Break part's `speed` dial bends its pitch, and `room` sets how much goes to the shared room.

To use a sound of your own, choose **File → Import Sound…**, then change `break` in the Break part's sound to the name shown in the status line.

# Crosswinds

Five fish cross one field of bars, each at its own angle. Choose **Examples → Crosswinds** or launch with `--crosswinds`. Every bar plays its pitch when any fish touches it, so the angle decides the melody and rhythm. One swims straight, one diagonally, and the others at `[3, 1]`, `[-1, 3]` and `[-5, 2]`. The bass takes two units per step. The field wraps, so each course returns to its start after a different time.

Stop, choose **Fish**, then drag from a fish to aim it somewhere else.
