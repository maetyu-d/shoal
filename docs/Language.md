# The Shoal language, from the ground up

Shoal is a language you draw. A piece is a grid of squares, some arrows called fish, and a few sounds. This guide starts with one square and ends with whole pieces. Each chapter adds one idea.

You can do everything here by drawing in the app. The guide also shows each idea as a small file, because a file states exactly what is on the grid. Every file and sound in this guide is run by the project's tests, so they all work as printed. To try one, save it with a name ending in `.shoal` and open it with **File → Open**.

If you would rather start by listening, open **Examples → Learn, Step by Step**. Its eight pieces follow chapters 1 to 9.

**Contents**

1. [Squares, fish and time](#1-squares-fish-and-time)
2. [A note](#2-a-note)
3. [A sound](#3-a-sound)
4. [Pitch from height](#4-pitch-from-height)
5. [Dials and lanes](#5-dials-and-lanes)
6. [Loops own what they enclose](#6-loops-own-what-they-enclose)
7. [Loose fish](#7-loose-fish)
8. [Actions](#8-actions)
9. [Arranging a piece](#9-arranging-a-piece)
10. [Building sounds](#10-building-sounds)
11. [Underneath: numbers, colours and shapes](#11-underneath-numbers-colours-and-shapes)
12. [Reference](#12-reference)

## 1. Squares, fish and time

The grid is a sheet of squares. Columns count from 0 at the left, rows from 0 at the top. So square 6, 2 is the seventh across and the third down.

A square can hold up to four things at once:

| In a square | What it is | Example |
| --- | --- | --- |
| **Paint** | A colour. White is empty, black is a wall | cyan |
| **Sign** | One character that acts when a fish arrives | `>` turns the fish east |
| **Action** | A longer instruction, written in words | `(cue 16)` |
| **Values** | Up to eight small numbers, 1 to 255 | a note's height |

A **fish** is an arrow that swims across the grid, one square at a time. Whatever it lands on happens. That is the whole of how a piece runs: nothing plays unless a fish arrives on it.

A fish keeps going straight until a sign turns it. The four arrows `>` `v` `<` `^` point it east, south, west and north. Four arrows at the corners of a rectangle make a fish swim round for ever.

**Time is distance.** Each step takes one unit of time, and there are four units to a beat. So one square is a sixteenth note, four squares are a beat, and a path of 16 squares is one bar. To make something happen later, put it further along the path.

## 2. A note

A note needs two squares: one where it starts and one where it stops.

- The sign `!` **starts** a note. So does the action `(trigger)`.
- The action `(release)` **stops** it.

Between them the fish is just travelling, and the note sounds for as long as that takes. Paint the squares of a note one colour so you can see it. The paint here is only for your eyes.

This is a complete piece. A fish swims round 16 squares, and four of them are a note:

```json
{
  "schema": "shoal", "version": 1,
  "settings": { "bpm": 100, "travel": [1, 1], "masterGain": 0.08 },
  "grid": { "width": 9, "height": 9, "cells": [
    [2, 2, 0, ">", 0],
    [6, 2, 11, "v", 2], [6, 3, 11, " ", 0], [6, 4, 11, " ", 0], [6, 5, 11, " ", 0],
    [6, 6, 0, "<", 1],
    [2, 6, 0, "^", 0]
  ] },
  "actions": [
    { "id": 1, "op": "release", "args": [] },
    { "id": 2, "op": "trigger", "args": [] }
  ],
  "instruments": [
    { "id": 1, "name": "Tone", "expr": "(out (mul (mul (wave 440) (env (gate) 0.01 0.25)) 0.5))" }
  ],
  "fish": [ { "id": 1, "x": 5, "y": 2, "dir": "E", "instrument": 1 } ]
}
```

Reading it from the top:

- **settings** gives the speed. `"travel": [1, 1]` is what makes each step take one unit.
- **cells** lists only the squares that hold something, as `[column, row, paint, sign, action, values]`. Paint 0 is white and 11 is cyan. A sign of `" "` means none. Action 0 means none.
- **actions** lists the worded instructions the squares refer to by number. Square 6, 2 has action 2, so the note starts there, and it also turns the fish south. Square 6, 6 has action 1, so the note stops there.
- **instruments** are the sounds. Chapter 3 explains this one.
- **fish** says where the fish starts, which way it faces and which sound it plays.

To make the note longer, move the `(release)` further along the path. To add a note, add another start and another stop.

## 3. A sound

A sound is written as a nest of brackets. Each pair of brackets is one piece of the sound: first its name, then what goes into it. Read from the inside out.

```lisp
(out (wave 440))
```

`(wave 440)` is a pure tone at 440 Hz, the A above middle C. `(out ...)` sends it to both speakers. On its own this never stops, so the next step is to make it follow the note:

```lisp
(out (mul (wave 440) (env (gate) 0.01 0.25)))
```

- `(gate)` is 1 while a note is held and 0 otherwise.
- `(env (gate) 0.01 0.25)` smooths that into a shape: it rises in 0.01 seconds and falls in 0.25.
- `(mul a b)` multiplies two things. A tone multiplied by that shape is a tone that fades in and out with the note.

Almost every sound in Shoal has these three layers: something that makes a tone, something that shapes it over the note, and `out`.

A brighter tone and a filter give the classic synthesiser voice:

```lisp
(out (mul (xwave (xsaw 64 64 100) 90) (env (gate) 0.01 0.2)))
```

- `(xsaw 64 64 100)` is a buzzy sawtooth. Its pitch is 440 × the first number ÷ the second, so 64 and 64 give 440 Hz and 32 and 64 give 220 Hz. The third number is its level, up to 127.
- `(xwave sound 90)` is a filter that removes the high, bright part. The number sets where it cuts: 60 is dull, 90 is warm, 116 is nearly open.

A fish plays one note at a time. For chords, use several fish, or mix several tones inside one sound with `(mix a b c)`.

That is enough to follow the next chapters. [Chapter 10](#10-building-sounds) comes back to sounds and builds basses, bells, drums and echoes. Every piece you can use is listed in the [reference](#sound-pieces).

## 4. Pitch from height

So far every note is the same pitch. To change that, give each note a **height**, a number from 1 upward stored as the first value in its squares. In the app, drag a note up or down with the **Note** tool.

The sound reads the height with `(geo h)` and uses it to pick from a list:

```lisp
(out (mul (wave (sequence (mul (geo h) 0.015625) 523.25 261.63 293.66 329.63 392 440)) (env (gate) 0.01 0.25)))
```

`(sequence position a b c ...)` gives one item from its list. With the position written as `(mul (geo h) 0.015625)`, height 1 picks the second item, height 2 the third, and so on. The height equal to the length of the list wraps round to the first item. So in the list above:

| Height | 1 | 2 | 3 | 4 | 5 | 6 |
| --- | --- | --- | --- | --- | --- | --- |
| Pitch in Hz | 261.63 | 293.66 | 329.63 | 392 | 440 | 523.25 |
| Note | C | D | E | G | A | high C |

The list decides the scale. A height can only ever choose a note from the list, so every melody you draw is in key. Change the list and the whole part changes key.

Here is a four-note tune. The height is the last item of each square:

```json
{
  "schema": "shoal", "version": 1,
  "settings": { "bpm": 100, "travel": [1, 1], "masterGain": 0.08 },
  "grid": { "width": 8, "height": 1, "cells": [
    [0, 0, 11, "!", 0, [1]], [1, 0, 0, " ", 1],
    [2, 0, 11, "!", 0, [3]], [3, 0, 0, " ", 1],
    [4, 0, 11, "!", 0, [5]], [5, 0, 0, " ", 1],
    [6, 0, 11, "!", 0, [6]], [7, 0, 0, " ", 1]
  ] },
  "actions": [ { "id": 1, "op": "release", "args": [] } ],
  "instruments": [
    { "id": 1, "name": "Tune", "expr": "(out (mul (mul (wave (sequence (mul (geo h) 0.015625) 523.25 261.63 293.66 329.63 392 440)) (env (gate) 0.01 0.25)) 0.5))" }
  ],
  "fish": [ { "id": 1, "x": 0, "y": 0, "dir": "E", "instrument": 1 } ]
}
```

This one has no arrows. A fish that swims off one edge of the grid comes back on the opposite edge, so a single row is already a loop.

**Height can choose anything, not only pitch.** A list of 0s and 1s turns a height into a switch. This is how one sound holds a whole drum kit:

```lisp
(out (mul (wave 55) (mul (env (gate) 0.001 0.2) (hold (sequence (mul (geo h) 0.015625) 0 1 0 1) (trig)))))
```

This drum sounds only on heights 1 and 3. Add a second drum with a different list and the two share one part. `(trig)` is a single tick at the start of each note, and `(hold value (trig))` keeps the value it had at that tick.

## 5. Dials and lanes

A **dial** is a number in a sound that you want to change while the piece plays. Write it in place of the number, with a name, a starting value and a range:

```lisp
(out (mul (xwave (xsaw 64 64 100) (dial filter 90 60 116)) (env (gate) 0.01 0.2)))
```

This is the voice from chapter 3, with its filter number replaced by a dial called `filter` that starts at 90 and can go from 60 to 116.

A **lane** draws a dial along the fish's path. Each square on the path can hold a level for the dial, as one more of the square's values. When the fish arrives, the dial moves to that level.

- A lane has a number of steps, say 6. Level 1 is the bottom of the dial's range and level 6 is the top.
- A square with no level leaves the dial where it was.
- A new note jumps straight to its level. A note that is already sounding glides to it.

In the app, a part's dials appear in the side panel. Choose one, then drag along the squares to draw it. This is the same idea as automation in other music programs, but it lives in the same squares as the notes, so a part carries its own movement wherever you copy it.

In a file, each lane names the dial it sets and which of the square's values it reads:

```json
{
  "schema": "shoal", "version": 1,
  "settings": { "bpm": 100, "travel": [1, 1], "masterGain": 0.08 },
  "grid": { "width": 8, "height": 1, "cells": [
    [0, 0, 11, "!", 0, [1, 1]], [1, 0, 11, " ", 0, [1, 2]],
    [2, 0, 11, " ", 0, [1, 3]], [3, 0, 11, " ", 0, [1, 4]],
    [4, 0, 11, " ", 0, [1, 5]], [5, 0, 11, " ", 0, [1, 6]],
    [6, 0, 0, " ", 1], [7, 0, 0, " ", 0]
  ] },
  "actions": [ { "id": 1, "op": "release", "args": [] } ],
  "instruments": [
    { "id": 1, "name": "Sweep",
      "expr": "(out@1 (mul@2 (mul@3 (xwave@4 (xsaw@5 32 64 100) (dial filter 90 60 116)) (env@6 (gate@7) 0.01 0.2)) 0.6))",
      "lanes": [ { "name": "filter", "op": 4, "arg": 1, "slot": 1, "y": 0, "height": 6, "low": 60, "high": 116, "paint": 2 } ] }
  ],
  "fish": [ { "id": 1, "x": 0, "y": 0, "dir": "E", "instrument": 1 } ]
}
```

One long note, with the filter opening one step per square. In the lane, `"op": 4` and `"arg": 1` point at the dial: piece number 4 of the sound (the `@4` after `xwave`), second input, counting from 0. `"slot": 1` says the levels are the second value in each square. The first value is always the note's height.

## 6. Loops own what they enclose

When a fish's path comes back to where it started, at least 8 squares round, it is a **loop**. A loop is a part of your piece: a bass line, a beat, a melody.

A loop owns every square it encloses. Those inside squares are not on the fish's path, so the fish never plays them. They are a second place to keep the part's dial levels: a map of how the part can sound, which chapter 7 puts to use.

Loops can sit inside loops. A square inside two loops belongs to both.

It helps to think of a loop as a ring road with a field in the middle. The ring is the tune, and it is read in order, round and round. The field is the tone, and it has no order at all, only places.

## 7. Loose fish

Every fish so far is tied to a sound and follows arrows. A **loose fish** has no sound. It ignores the arrows, swims in a straight line at any angle, and bounces off the edges of the grid. It moves slowly, one square per beat.

Loose fish are how a piece arranges itself. Three rules do the work:

1. **A loop waits to be visited.** When a piece has any loose fish, each loop stops at its first square and waits. It starts again, exactly on the bar, once a loose fish has swum inside it. When no fish is inside any more, it finishes its round and waits again.
2. **Where the fish is sets the sound.** While a loose fish is inside a loop, the part's dials take the levels of the square the fish is on. As the fish crosses the field, the sound changes with it.
3. **The tune steers the fish.** When the part is sounding a high note, the visiting fish turns a little clockwise. On a low note it turns the other way. So the melody bends the route of the fish that is arranging it.

Two more things can happen:

- **Meeting.** When two loose fish come within a square of each other, they swap directions. A part can wait for that instead of for a visit, which suits a crash or a fill.
- **Wake.** A loose fish with a wake picks up the dial levels of each square it crosses and puts them down on the next one. Over time it drags the sound around the field, so the piece slowly changes and never quite repeats.

In a file, a loose fish looks like this. The direction `[2, 1]` means two squares across for every one down:

```json
{
  "schema": "shoal", "version": 1,
  "settings": { "bpm": 100, "travel": [1, 1], "masterGain": 0.08 },
  "grid": { "width": 10, "height": 8, "cells": [
    [2, 1, 11, ">", 2, [1]], [3, 1, 11, " ", 0, [1]], [4, 1, 0, " ", 1],
    [7, 1, 0, "v", 0], [7, 6, 0, "<", 0], [2, 6, 0, "^", 0]
  ] },
  "actions": [
    { "id": 1, "op": "release", "args": [] },
    { "id": 2, "op": "trigger", "args": [] }
  ],
  "instruments": [
    { "id": 1, "name": "Tone", "expr": "(out (mul (mul (wave 330) (env (gate) 0.01 0.25)) 0.5))" }
  ],
  "fish": [
    { "id": 1, "x": 2, "y": 1, "dir": "E", "instrument": 1 },
    { "id": 201, "x": 4, "y": 3, "dir": [2, 1], "drift": true, "rate": [4, 1] }
  ]
}
```

Add `"wake": true` to give the loose fish a wake.

## 8. Actions

Signs are single characters. **Actions** are the instructions that need words or numbers. They are written the same way as sounds: a name, then what it needs, in brackets.

```text
(trigger)
(release)
(wait 2)
(wait 1/2)
(sustain 4)
(cue 16)
(play Bass 4)
(meet 16)
(heading 2 1)
(jump 0 0)
```

In the app, select a square with **Look** and type the action into the side panel. Parts are called by name, as in `(play Bass 4)`. Put a name that has spaces in quotes. Write fractions as `1/2`, not `0.5`.

The ones you will use most:

| Action | What it does |
| --- | --- |
| `(trigger)` `(release)` | Start and stop a note |
| `(sustain 4)` | Start a note, hold the fish for 4 units, then stop the note |
| `(wait 2)` | Hold the fish for 2 units. The note keeps sounding |
| `(rest 2)` | Stop the note and hold the fish for 2 units |
| `(rate 2)` | From now on this fish takes twice as long over every wait and step. `(rate 1/2)` is double speed |
| `(cue 16)` | Hold the fish until its part is visited, then go on the next multiple of 16 units |
| `(meet 16)` | The same, but it waits for two loose fish to meet |
| `(play Bass 4)` | Act as a visit to the part called Bass. Heights above 4 turn the arriving fish clockwise, below 4 the other way. Use 0 for no turning |
| `(heading 2 1)` | Swim two across for every one down. Any direction works |
| `(jump 0 0)` | Go to that square next, taking no time |
| `(die)` | The fish stops for good |

Loops and loose fish use `cue` and `play` for you. Chapter 7's rules are those two actions, applied automatically. You only write them yourself when you want something different, such as a part that comes in every 64 units instead of every 16.

## 9. Arranging a piece

Putting it together, a piece is built like this:

1. **Draw a loop for each part.** Its length round is its length in time: 16 squares for one bar, 64 for four.
2. **Put notes on it**, with heights for pitch.
3. **Give its sound dials**, and draw lanes along the loop for movement that repeats with the tune.
4. **Fill the inside** with dial levels for movement that depends on the arrangement.
5. **Place parts inside or beside each other.** Parts that should play together go one inside the other. Parts that should take turns go side by side.
6. **Release one or two loose fish** and aim them. Where they go is the arrangement.

**Examples → Learn, Step by Step** builds exactly this, one step per piece, and ends with a full song. The [examples guide](../examples/README.md) describes each one.

## 10. Building sounds

Chapter 3 made a tone, shaped it and sent it out. This chapter builds the sounds a piece needs. In the app, sounds are edited in the **Nest** view or directly on the grid with **Look**. **Choose operator → Voices** gives a ready-made voice to start from.

### Two kinds of number

Sound pieces come in two families, and they count differently.

- **Plain pieces** such as `wave`, `env`, `mul`, `delay` use everyday units: Hz, seconds, and levels from 0 to 1.
- **Pieces starting with x**, and `shenv`, come from a family of synthesiser languages that count in small whole numbers. For these, **128 means full** and 64 means half.

Both families make complete voices and can be mixed in one sound. The plain pieces come first because they need no conversion. Then three rules cover most of the x pieces.

**Pitch is a ratio.** `(xsaw 64 64)` plays 440 Hz × the first number ÷ the second. Change the first number for pitch. The second also changes the level, so leave it at 64.

| First number | 16 | 24 | 32 | 48 | 64 | 96 | 128 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Pitch in Hz | 110 | 165 | 220 | 330 | 440 | 660 | 880 |

**Extra numbers multiply, then add.** After the inputs a piece needs, a third number is a level, where 128 is full. A fourth is added on. So `(xsaw 64 64 100)` is a sawtooth at about three-quarters level.

**Filter numbers are steps, not Hz.** `(xwave sound 90)` removes everything above its number, and `(xsalt sound 90)` removes everything below. Every 18 steps doubles the frequency:

| Filter number | 54 | 72 | 90 | 108 | 126 |
| --- | --- | --- | --- | --- | --- |
| Cuts at about | 240 Hz | 480 Hz | 960 Hz | 1.9 kHz | 3.8 kHz |

### A voice in everyday units

The plain family has everything a classic synthesiser voice needs: a bright tone, a filter and an envelope with four stages.

```lisp
(out (mul (low (sawtooth 110) 900 0.4) (adsr (gate) 0.01 0.15 0.6 0.3)))
```

- `(sawtooth 110)` is a bright, buzzy tone at 110 Hz. `(tri 110)` is a soft, flute-like one, and `wave` and `pulse` from chapter 3 work here too.
- `(low sound 900 0.4)` removes what is above 900 Hz. The last number is the ring, from 0 to just under 1: it lifts the sound right at 900 Hz, which gives the filter its voice. `high` removes what is below its frequency, and `band` keeps only what is near it.
- `(adsr (gate) 0.01 0.15 0.6 0.3)` rises in 0.01 seconds, falls for 0.15 seconds to a level of 0.6, holds there while the note lasts, and fades in 0.3 seconds once it ends.

**Notes that touch.** While one note runs straight into the next, `(gate)` stays at 1, so an `adsr` carries on without starting again. That suits a smooth bass or lead. To strike every note, use `(strike)` in place of `(gate)`. It is the same, but dips for an instant at the start of each note:

```lisp
(out (mul (tri 330) (adsr (strike) 0.002 0.15 0 0.15)))
```

The filter's frequency can be any sound, so a second envelope can open and close it on every note:

```lisp
(out (mul (low (sawtooth 110) (add 200 (mul 2400 (adsr (gate) 0.005 0.25 0.1 0.2))) 0.6) (adsr (gate) 0.005 0.2 0.5 0.2)))
```

The filter starts at 2600 Hz and closes to 440 Hz in a quarter of a second. Make the 2400 a dial and a lane can draw how bright each note is.

**Pitch by key number.** `(note 69)` is 440 Hz, and each step is one key on a piano, so 60 is middle C and 72 is the C above. A tune can then be written as keys:

```lisp
(out (mul (tri (note (sequence (mul (geo h) 0.015625) 72 60 64 67))) (adsr (gate) 0.005 0.1 0.5 0.2)))
```

Heights 1, 2 and 3 play C, E and G, and height 4 the C above. The app shows the note names on the bars, as it does for the other tones.

**A bell in one piece.** `(fm hz ratio depth)` is a tone whose pitch is wobbled by a second tone, `ratio` times as fast. Depth is how hard: 0 is pure, 1 to 3 is bright, more is clangy. Whole ratios such as 2 give horn and organ sounds, and others such as 3.5 give bells.

```lisp
(out (mul (fm 220 3.5 (mul 4 (adsr (gate) 0.001 0.4 0.1 0.4))) (adsr (gate) 0.002 0.6 0 0.6)))
```

**Grit.** `(drive sound push)` presses a sound against a soft ceiling. A push of 1 barely changes it and 4 or more makes it growl. Whatever goes in, it never comes out louder than 1.

```lisp
(out (mul (mul (drive (low (sawtooth 55) 400 0.7) 4) (adsr (gate) 0.005 0.1 0.8 0.1)) 0.5))
```

### Bigger, sharper tones

Three more tones, all clean on high notes:

```lisp
(out (mul (super 110 0.6) (mul (adsr (gate) 0.02 0.2 0.7 0.4) 0.7)))
```

- `(super hz spread)` is seven sawtooths at once, drifting apart as the spread goes from 0 to 1. One piece makes a huge pad or lead.
- `(hollow hz width)` is `pulse` without the rough edge. Moving the width slowly, as in `(hollow 110 (add 0.5 (mul 0.35 (wave 0.4))))`, makes one tone swirl.
- `(tear hz ratio)` is a sawtooth cut off and restarted by another. The pitch stays at `hz` and the ratio, from 1 up, changes only the colour. Sweep it for a tearing, vocal lead:

```lisp
(out (mul (tear 110 (add 1 (mul 5 (adsr (strike) 0.005 0.6 0.1 0.2)))) (mul (adsr (gate) 0.005 0.1 0.8 0.1) 0.6)))
```

**A heavier filter.** `(deep sound hz ring)` removes highs twice as steeply as `low`, and its ring can go all the way to 1, where it sings a note of its own. It is the one for squelching bass:

```lisp
(out (mul (deep (sawtooth 55) (add 90 (mul 1600 (adsr (strike) 0.003 0.2 0.05 0.1))) 0.85) (adsr (gate) 0.003 0.1 0.8 0.08)))
```

**Sliding between notes.** `(glide value seconds)` takes that long to move to each new value, evenly in pitch. Put it round the pitch:

```lisp
(out (mul (hollow (glide (note (sequence (mul (geo h) 0.015625) 48 36 43 46)) 0.09) 0.4) (mul (adsr (gate) 0.005 0.1 0.8 0.1) 0.5)))
```

### Plucked and struck

These two make a whole note by themselves. Each needs something to set it off, usually `(strike)`, and rings for the number of seconds you give, however short the note is.

```lisp
(out (pluck (strike) 220 2.5 0.6))
```

`(pluck strike hz ring bright)` is a string. Bright runs from 0, a soft thumb, to 1, a hard pick.

```lisp
(out (mul (chime (strike) 440 1.2 0.2) 0.7))
```

`(chime strike hz ring metal)` is something hit with a mallet. Metal runs from 0, a wooden bar whose knock dies at once, to 1, a metal tube that keeps ringing.

### Ready-made drums

Each of these is a whole drum. Like the plucks, they need a strike and ring for the time you give.

```lisp
(out (kick (strike) 50 0.4 0.5))
```

- `(kick strike hz ring punch)` is a low tone that starts high and drops. Punch, from 0 to 1, is how far it drops: 0 is a soft thud and 1 a hard knock.
- `(snare strike hz ring snap)` mixes a drum skin with hiss. Snap runs from 0, all skin, to 1, nearly all hiss.
- `(hat strike ring metal)` is a cymbal. A ring of 0.05 is a closed hat and 0.5 an open one. Metal runs from 0, plain hiss, to 1, a hard clang.

One loop can play all three, with the note's height choosing the drum:

```lisp
(out (mul (sequence (mul (geo h) 0.015625) 0 (kick (strike) 50 0.4 0.5) (snare (strike) 190 0.2 0.6) (hat (strike) 0.08 0.5)) 0.8))
```

### Voices and grit

`(vowel sound mouth)` shapes a sound like a mouth. 0 to 4 are *ah*, *eh*, *ee*, *oh* and *oo*, and numbers between slide from one to the next. Give it a bright tone and move the mouth, and it talks:

```lisp
(out (mul (vowel (tear 110 2.5) (mul 3 (adsr (strike) 0.15 0.3 0.3 0.2))) (adsr (gate) 0.005 0.1 0.8 0.1)))
```

`(crush sound bits rate)` makes a sound coarse, like an old sampler. Fewer bits add crackle and a lower rate adds a metallic ring:

```lisp
(out (mul (crush (wave (add 60 (mul 200 (adsr (strike) 0 0.05 0 0.05)))) 5 7000) (adsr (strike) 0.001 0.3 0 0.3)))
```

### Moving by itself

- `(fall strike seconds)` is the simplest envelope: full at the strike, then an even fade that is gone after that many seconds. Use it wherever `adsr` is more than you need.
- `(drift speed)` wanders smoothly between -1 and 1, reaching a new random place that many times a second. Where `(wave 0.3)` always swings the same way, `drift` never quite repeats.
- `(morph hz shape)` is a tone that changes shape. 0 is `wave`, 1 is `tri`, 2 is `sawtooth` and 3 is hollow, and numbers between are between.

Together they make a tone that is never still:

```lisp
(out (mul (morph 220 (add 1.5 (mul 1.5 (drift 0.8)))) (adsr (gate) 0.05 0.2 0.8 0.4)))
```

### Envelopes with stages

`env` only rises and falls. `shenv` draws any shape, as a list of stages. Each stage is three numbers: where to go, how many milliseconds to take, and what curve to follow.

```lisp
(out (xmul (wave 440) (shenv (trig) 128 5 0 40 150 1 0 400 1)))
```

This one starts at each note's tick and has three stages: up to 128 in 5 ms, down to 40 in 150 ms, then down to 0 in 400 ms. That is a sharp attack, a quick drop and a long tail. The curve is 0 for a straight line, 1 for a fast-then-slow curve, 2 for slow-then-fast, and 3 to jump.

A `shenv` counts as the x pieces do, so multiply by it with `xmul`, which treats 128 as full. A plain `mul` would make it 128 times too loud.

Unlike `env`, a `shenv` runs to its end whatever happens to the note. This suits drums and plucks, which should ring out however short the note is.

### A bass with a moving filter

The classic synthesiser voice is a bright tone through a filter that opens and closes on every note. A `shenv` goes where the filter number was, and its targets are filter numbers:

```lisp
(out (mul (xmul (xwave (xsaw 32 64 100) (shenv (trig) 118 6 2 56 200 1)) (shenv (trig) 128 4 0 76 120 1 0 110 1)) 0.5))
```

The first `shenv` opens the filter to 118 in 6 ms and closes it to 56 over 200 ms. The second shapes the loudness. Replace the 118 with a dial and a lane can draw how hard each note bites, which is how the acid lines in **Examples → Acid Breaks** work. Hear a simpler one in **Examples → Sounds → Night Tide**.

Two more tones to put through the filter:

```lisp
(out (mul (xwave (xsquare (xhorn 64 128) 0 64) 100) (env (gate) 0.01 0.2)))
```

`xsquare` turns the soft tone inside it into a hollow, reedy one. The number after it, here 0, moves the point where it flips, which changes the tone from hollow to thin.

```lisp
(out (mul (mix (xsaw 32 64 60) (xsaw 32 63.6 60)) (env (gate) 0.01 0.3)))
```

Two sawtooths a hair apart in pitch drift against each other and sound wide and thick. This is the usual way to make a pad.

### A bell

For glassy and metallic sounds, let one tone wobble the pitch of another, very fast. Put one `xhorn` inside another, where the pitch number would be:

```lisp
(out (mul (xmul (xhorn (xhorn 64 64 (shenv (trig) 120 2 0 14 260 1) 64) 32) (shenv (trig) 128 2 0 60 140 1 0 180 0)) 0.5))
```

The inner `xhorn` has two extra numbers. Its level, here a `shenv`, is how hard it wobbles the outer tone: more is brighter and more clangy. Because it is an envelope, the note starts bright and mellows. The last number, 64, sets the pitch of the note: 64 gives 440 Hz and 32 gives 220. Hear this in **Examples → Sounds → Glass Keys**.

### Drums

A kick drum is a low tone whose pitch drops quickly:

```lisp
(out (xmul (wave (add 47 (mul (xpulse (trig)) 190))) (shenv (trig) 128 1 0 92 120 0 0 170 1)))
```

`(xpulse (trig))` is a short spike at the start of the note. It is added to the pitch, so the tone starts high and falls to 47 Hz in a moment. That fall is the thump.

Snares and hats are noise with the low part removed:

```lisp
(out (xmul (xsalt (xsmoke) 96) (shenv (trig) 128 1 0 40 45 1 0 150 1)))
```

`(xsmoke)` is hiss. A higher number in `xsalt` leaves only the top of it, for a hat. A shorter envelope makes it tighter. [Chapter 4](#4-pitch-from-height) showed how a note's height can choose between several drums in one sound.

### Plucks and strings

```lisp
(out (mul (xstring (trig) 7 1 1) 0.5))
```

A plucked tone that dies away by itself. Its pitch is 55 Hz × (the number + 1), so 7 gives 440 Hz. The last two numbers are not used yet. The older set below has fuller strings, and a `water` piece that sounds like drops.

### Movement inside a sound

A slow wave can move a number without any lane:

```lisp
(out (mul (xwave (xsaw 32 64 100) (add 80 (mul (xmount 8 1) 20))) (env (gate) 0.01 0.2)))
```

`(xmount 8 1)` swings between -1 and 1 four times a second. Its speed is half its first number divided by its second, in Hz. Here it moves the filter between 60 and 100. Use a lane when the movement should follow the tune, and a slow wave when it should go its own way.

A sound can also step through a list by its own clock:

```lisp
(out (mul (xsaw (sequence (clock 240 bpm) 32 48 64 48) 64 100) (env (gate) 0.01 0.3)))
```

`(clock 240 bpm)` ticks four times a second, and `sequence` moves along its list at each tick. One held note now plays a rippling figure. A clock can count in `bpm`, `hz`, `ms` or `seconds`, and a `shenv` given a clock restarts on every tick.

### Echo, and using one thing twice

To use part of a sound in two places, give it a number with `@` and refer to it with `tap`:

```lisp
(out (mix (mul@2 (wave 440) (env (gate) 0.005 0.1)) (mul (comb (tap 2) 0.25 0.5 1) 0.4)))
```

The short tone is piece 2. It is heard directly, and `(tap 2)` also feeds it into `comb`, which repeats it every 0.25 seconds, each repeat half as loud. The last number of `comb` is the longest time it will ever need.

The same trick makes a sound wide. Send it to the left as it is and to the right a few thousandths of a second late:

```lisp
(stereo (mul@2 (wave 440) (env (gate) 0.01 0.2)) (delay (tap 2) 0.012 0.05))
```

### Thickness, room and place

Three pieces finish a sound.

```lisp
(out (reverb (chorus (mul (low (sawtooth 220) 1500 0.2) (adsr (gate) 0.3 0.3 0.8 0.8)) 0.5 0.6) 0.8 0.35))
```

- `(chorus sound speed depth)` adds a copy that drifts slightly out of time, so one tone sounds like several. Speed is in Hz and depth runs from 0 to 1.
- `(reverb sound size wet)` puts the sound in a room. Size runs from 0, a cupboard, to 1, a cathedral. Wet is how much room to mix in, from 0 for none to 1 for only the room.

Two more move or repeat a sound:

- `(phaser sound speed depth)` sweeps soft notches through it, for a slow, watery swirl.
- `(echo sound seconds repeat dark)` gives the sound and then its repeats. Repeat is how loud each one is beside the last, and dark dulls them as they go, as distance does. The longest time is 2 seconds. At 90 bpm three quarters of a beat is 0.5 seconds.

```lisp
(out (echo (mul (phaser (super 220 0.4) 0.3 0.9) (mul (adsr (strike) 0.005 0.12 0 0.12) 0.7)) 0.5 0.55 0.5))
```

**Keeping time.** `(beats n)` is how many seconds that many beats last at the piece's tempo. Use it anywhere a time is wanted and it follows when you change the tempo:

```lisp
(out (echo (mul (tri 660) (fall (strike) 0.15)) (beats 0.75) 0.5 0.4))
```

**One room for everything.** A `reverb` inside a sound is a room for that part alone. To put several parts in the same room, wrap each in `send`:

```lisp
(out (send (mul (tri 660) (adsr (strike) 0.005 0.2 0 0.2)) 0.3))
```

`(send sound amount)` passes its sound on unchanged and also puts that much of it into a room the whole piece shares. The room comes back on both speakers, a little different on each side, and keeps ringing after the part has stopped. Its size, from 0 to 1, is the last number in **Grid setup**, or `"room"` in a file's settings.

`pan` goes in place of `out` and puts the sound somewhere between the speakers, from -1 on the left to 1 on the right. The place can move:

```lisp
(pan (mul (tri 660) (adsr (gate) 0.005 0.1 0.3 0.2)) (wave 0.5))
```

A filter with plenty of ring turns hiss into wind, and a slow wave makes it gust:

```lisp
(out (mul (band (noise) (add 900 (mul 600 (wave 0.3))) 0.9) (env (gate) 0.3 0.8)))
```

Hear many of these pieces together in **Examples → Lantern Reef**, and the drums, recordings and mixing pieces in **Examples → Drowned Radio**.

### Recorded sounds

A piece can carry recorded sounds of its own: a drum hit, a voice, a whole breakbeat. In the app choose **File → Import Sound…** and pick a WAV file. It is stored inside the project under a short name made from the file's name, and travels with the piece when you save or share it. A project holds up to 16 sounds of up to 20 seconds each.

```lisp
(out (sample hit (strike) 1 0))
```

`(sample name strike speed start)` plays the sound once from each strike.

- **Speed** 1 is as recorded, 2 is twice as fast and an octave up, 0.5 is half speed and an octave down. A negative speed plays it backwards.
- **Start** is where to begin, from 0 at the beginning to 1 at the end.

Because start can be anything, a note's height can choose which part of a recording plays. This is how a breakbeat is chopped. With a break of eight beats, each height plays from a different beat:

```lisp
(out (mul (sample hit (strike) 1 (sequence (mul (geo h) 0.015625) 0.875 0 0.125 0.25 0.375 0.5 0.625 0.75)) (adsr (gate) 0.001 0.05 1 0.02)))
```

The `adsr` cuts each slice off when its note ends, so short notes make short chops. Put the speed on a dial and a lane can bend the pitch. Hear and redraw one in **Examples → Sounds → Chopped**.

**Stretching a recording.** `(grains name speed place length)` plays four small overlapping pieces of a recording at a time, over and over. Place, from 0 to 1, is where in the recording they come from, and length is how long each one is in seconds. Speed changes only the pitch. Hold the place still and one moment is frozen into a steady tone. Move it slowly and the recording is stretched without changing pitch:

```lisp
(out (mul (grains hit 1 (add 0.3 (mul 0.2 (drift 0.5))) 0.15) (adsr (gate) 0.2 0.2 0.9 0.6)))
```

Unlike `sample` it never stops by itself, so wrap it in an envelope.

### Balancing a mix

- `(tone sound bass mid treble)` turns three parts of a sound up or down, in decibels. 0 leaves a part alone, 6 is about twice as strong and -6 about half.
- `(squash sound amount)` evens out loud and quiet. Quiet parts come up, and full level stays where it is. Amount runs from 0 to 1.
- `(shift sound steps)` moves a finished sound up or down by that many piano keys. 12 is an octave. It suits effects and thickening more than exact tunes, as it wobbles a little.

```lisp
(out (squash (tone (mul (mix (sawtooth 110) (shift (sawtooth 110) 12)) (mul (fall (strike) 0.6) 0.4)) 4 -3 2) 0.4))
```

**Making way.** `(duck sound key amount seconds)` turns a sound down while another one, the key, is heard, and brings it back over that many seconds. The usual use is a bass that dips under every kick. If the kick is played by fish 1, put this in the bass:

```lisp
(out (duck (mul (sawtooth 55) (adsr (gate) 0.01 0.1 0.9 0.1)) (mul 4 (meter 1 peak)) 0.8 0.2))
```

`(meter 1 peak)` is how loud fish 1 is. The 4 makes sure an ordinary level counts as full.

### The older set

The x pieces are tidy versions of an older, wilder set, modelled on a small hardware synthesiser called the Shnth. Those pieces are still here, under **Choose operator → Shlisp**, and are worth exploring for strange sounds: `string`, `shzither` and `water` for plucked and struck things, `fog`, `haze` and `swamp` for clouds of grains, `togo` and `ladder` for stepping through lists, `fourses` for lopsided waves.

Their numbers run from -128 to 127 and pitches are not in Hz, so tune them by ear. Extra numbers still multiply and then add. Hear them in **Examples → Sounds → Undertow**, where strings, grains and water drops all follow one stepping list.

### Good to know

- **Very high notes can sound rough.** `pulse` and the x and older tones are simple ones and pick up a gritty edge near the top of the range. A filter tames it. `sawtooth`, `super`, `hollow`, `tear`, `morph`, `tri`, `wave` and `fm` stay clean.
- **A `reverb` or `echo` rings on after the note.** That is usually what you want, but it means a part takes a moment to fall silent.
- **Every part of a sound runs all the time**, even a list item that is not chosen at the moment.
- **Noise is repeatable.** A piece sounds the same each time unless you change its seed.
- **Nothing comes out over full level.** If a piece gets too loud, a limiter turns the whole mix down for a moment where it used to distort. It is still better to lower the piece's gain, so the loudest moments keep their punch.
- **Changing a sound while it plays** is smooth: the old version fades into the new one.
- **A sound that ignores the note never stops.** If nothing in it uses `(gate)` or `(trig)`, it keeps sounding after the note ends.

## 11. Underneath: numbers, colours and shapes

Chapters 1 to 9 are the part of the language made for writing music. Underneath it is a small general-purpose language, in which paint itself is the program. You can make a great deal of music without it. It is there when you want a fish to count, decide or change the grid as it plays.

### The stack

Each fish carries a pile of numbers called its stack. Instructions put numbers on top and take them off the top.

```text
(push 3)
(push 4)
(add)
(dup)
(drop)
(swap)
```

After the first three of these the stack holds 7. Numbers are whole numbers or exact fractions. Besides the stack, each fish has 256 numbered stores:

```text
(push 12)
(push 0)
(store)
(push (reg 0))
```

This puts 12 in store 0, then reads it back. A sound can read a store too, with `(reg 0)`, so a fish can count something and its sound can follow.

### Signs that decide

| Sign | What it does |
| --- | --- |
| `_` | Takes the top number. Zero sends the fish east, anything else west |
| `\|` | Takes the top number. Zero sends the fish south, anything else north |
| `?` | Picks one of the four directions at random |
| `/` and `\` | Mirrors. They turn the fish as a mirror at that slant would |
| `#` | Jumps over the next square |
| `*` | Makes a second fish here, facing to the right of this one |
| `@` | The fish stops for good |

Randomness is repeatable. A piece plays the same way every time unless you change its seed in the settings.

### Colour crossings

There are 18 colours: six hues (red, yellow, green, cyan, blue, magenta), each in dark, normal and light.

When a fish steps directly from one colour onto a different colour, the **change** between them is an instruction. White in between means nothing happens, and so does stepping onto the same colour. This is why the notes in this guide use one colour with white around them.

Count how many hues forward the fish moved, and how many steps lighter (wrapping round from light to dark):

| Hues forward | Same lightness | One lighter | Two lighter |
| --- | --- | --- | --- |
| 0 | nothing | wait | rest |
| 1 | push | duplicate | store |
| 2 | add | multiply | read |
| 3 | trigger | bind | release |
| 4 | subtract | divide | paint a square |
| 5 | drop | swap | rotate top three |

Where a number is needed, it is the size of the shape the fish just left, counted in squares. So "push" puts that size on the stack, and "wait" waits that many units. A bigger shape is a bigger number or a longer wait.

### Shapes are numbers

Touching squares of one colour form a shape. When a fish enters a shape, it measures it. Actions and sounds can use the measurements by name:

| Name | Meaning |
| --- | --- |
| `a` | Area: how many squares |
| `w`, `h` | Width and height. A note's stated height replaces `h` |
| `p` | Length of its outline |
| `o` | How many holes it has |
| `n` | How many other shapes touch it |
| `ix`, `iy` | Where the fish came in, from the shape's top left |
| `depth`, `span` | The shape's size along and across the fish's direction |
| `forward`, `lateral` | Where the fish came in, along and across its direction |
| `d` | The direction it came in: 0 east, 1 south, 2 west, 3 north |
| `v` | How many times this fish has entered this shape before |

In an action write the name, as in `(push depth)`. In a sound write `(geo depth)`.

```text
(push depth)
(push v)
(wait a)
```

Because `depth` and `span` depend on the direction of travel, two fish entering one rectangle from different sides get different numbers from the same drawing.

### Fish that talk and listen

```text
(send 2 pop)
(recv)
(signal 1)
(sync 1)
(sample 0 peak)
(until 0 rms lt 1/10)
(spawn 1)
```

- `(send 2 pop)` takes the top number and posts it to fish 2. `(recv)` waits for the post and puts it on the stack.
- `(signal 1)` calls out event 1. `(sync 1)` waits until someone does.
- `(sample 0 peak)` puts this fish's own loudness on the stack. `(until 0 rms lt 1/10)` waits until it is quieter than a tenth. Use another fish's number in place of 0 to listen to that fish. This lets the sound steer the piece that is making it.
- `(spawn 1)` makes a new fish here, heading south.

### Fish that redraw the grid

```text
(paint 11 3 4)
(erase 3 4)
(move 3 4 1 0)
(clone 3 4 0 2)
(turn 3 4 1)
(mirror 3 4 x)
(grow 3 4)
(shrink 3 4)
(hue 3 4 1)
(invert 3 4)
```

Each names a square by column and row. `paint` and `erase` change that one square. The rest change the whole shape that square belongs to: slide it, copy it, turn it a quarter, flip it, fatten it, thin it, shift its hue, or swap light for dark. Since shapes are numbers and colours are instructions, a fish that redraws the grid is rewriting the piece while it plays.

## 12. Reference

### Signs

| Sign | Does | Sign | Does |
| --- | --- | --- | --- |
| `>` `v` `<` `^` | Head east, south, west, north | `!` | Start a note |
| `/` `\` | Mirror | `.` | Wait one unit |
| `?` | Random direction | `~` | Push this fish's last sound level |
| `_` `\|` | Decide east or west, south or north | `:` `$` | Duplicate, drop |
| `#` | Jump over one square | `g` `p` | Read, set a square's paint |
| `*` | Make a second fish | `&` | Swap top numbers with a fish met here |
| `@` | Stop for good | | |

### Actions

| Group | Actions |
| --- | --- |
| Notes | `(trigger)` `(release)` `(sustain n)` `(bind Part)` |
| Time | `(wait n)` `(rest n)` `(rate n)` `(yield)` |
| Movement | `(heading across down)` `(jump x y)` `(spawn dir)` `(die)` |
| Arranging | `(cue steps)` `(meet steps)` `(play Part middle)` |
| Stack | `(push n)` `(add)` `(sub)` `(mul)` `(div)` `(dup)` `(swap)` `(rot)` `(drop)` `(store)` `(read)` |
| Talking | `(send fish n)` `(recv)` `(signal n)` `(sync n)` |
| Listening | `(sample fish how)` `(until fish how test n)` |
| Redrawing | `(paint p x y)` `(erase x y)` `(move x y dx dy)` `(clone x y dx dy)` `(turn x y n)` `(mirror x y axis)` `(grow x y)` `(shrink x y)` `(hue x y n)` `(invert x y)` |
| Sound | `(tune step low high)` |

Where an action takes a number you can write a whole number, a fraction such as `3/4`, a shape measurement such as `depth`, a store such as `(reg 0)`, the word `pop` for the top of the stack, or `fish` for the fish's own number. *How* is one of `mono`, `left`, `right`, `rms`, `peak`. *Test* is one of `lt`, `le`, `eq`, `ge`, `gt`.

### Sound pieces

**Everyday pieces.** Units are Hz, seconds and levels from 0 to 1.

| Piece | What it gives |
| --- | --- |
| `(wave hz)` | A pure tone |
| `(pulse hz width)` | A hollow tone. Width runs from 0 to 1 |
| `(sawtooth hz)` `(tri hz)` | A bright, buzzy tone and a soft one |
| `(fm hz ratio depth)` | A tone wobbled by another, ratio times as fast. More depth is brighter |
| `(super hz spread)` | Seven sawtooths drifting apart |
| `(hollow hz width)` | `pulse` without the rough edge |
| `(tear hz ratio)` | A sawtooth restarted by another. Ratio is colour, from 1 to 32 |
| `(pluck (strike) hz ring bright)` | A plucked string that rings for that many seconds |
| `(chime (strike) hz ring metal)` | A struck bar, from wood at 0 to metal at 1 |
| `(sample name strike speed start)` | Plays a recorded sound kept in the project. Start runs from 0 to 1 |
| `(grains name speed place length)` | Four overlapping pieces of a recorded sound, taken from one place in it |
| `(morph hz shape)` | A tone that moves from pure at 0 through soft and buzzy to hollow at 3 |
| `(kick (strike) hz ring punch)` | A bass drum |
| `(snare (strike) hz ring snap)` | A snare drum, from skin at 0 to hiss at 1 |
| `(hat (strike) ring metal)` | A cymbal, from hiss at 0 to clang at 1 |
| `(note key)` | The Hz of a piano key. 69 is 440 Hz and 60 is middle C |
| `(noise)` | Hiss |
| `(dust rate)` | Random clicks, about that many a second |
| `(gate)` `(trig)` | 1 while a note is held, and one tick at its start |
| `(strike)` | As `(gate)`, but dips at the start of each note, so notes that touch each count |
| `(glide value seconds)` | Slides to each new value, evenly in pitch |
| `(fall (strike) seconds)` | Full at the strike, then an even fade |
| `(drift speed)` | Wanders smoothly between -1 and 1 |
| `(beats n)` | How many seconds that many beats last |
| `(env (gate) rise fall)` | A shape that rises and falls with the note, in seconds |
| `(adsr (gate) rise fall level fade)` | Rises, falls to a held level, and fades when the note ends |
| `(slew sound up down)` | Smooths changes, with separate times for rising and falling |
| `(hold value (trig))` | Keeps the value it had at the tick |
| `(walk clock step)` | A value that wanders by a random amount at each tick |
| `(res sound hz amount)` | Rings at one pitch. Amount runs from 0 to just under 1 |
| `(low sound hz ring)` `(high sound hz ring)` | Remove what is above, or below, a frequency. Ring runs from 0 to just under 1 |
| `(band sound hz ring)` | Keeps only what is near a frequency |
| `(deep sound hz ring)` | Removes highs twice as steeply. At a ring of 1 it sings |
| `(vowel sound mouth)` | *Ah*, *eh*, *ee*, *oh*, *oo*, from 0 to 4 |
| `(crush sound bits rate)` | Coarser: 1 to 16 bits, at that many steps a second |
| `(drive sound push)` | Presses against a soft ceiling, for grit. Never louder than 1 |
| `(tone sound bass mid treble)` | Turns three parts of a sound up or down, in decibels |
| `(squash sound amount)` | Evens out loud and quiet |
| `(duck sound key amount seconds)` | Makes way for another sound, the key |
| `(shift sound steps)` | Moves a sound by that many piano keys |
| `(leak sound amount)` | A simple smoother |
| `(clip sound limit)` `(fold sound limit)` | Flattens, or folds back, anything beyond the limit |
| `(delay sound seconds longest)` | One late copy |
| `(comb sound seconds feedback longest)` | Repeating echoes |
| `(chorus sound speed depth)` | Adds a drifting copy, to thicken |
| `(phaser sound speed depth)` | A slow, watery sweep |
| `(echo sound seconds repeat dark)` | The sound and its repeats, up to 2 seconds apart |
| `(send sound amount)` | Passes the sound on, and puts that much into the room the piece shares |
| `(reverb sound size wet)` | A room. Size and wet run from 0 to 1 |
| `(mul a b)` `(add a b)` `(sub a b)` `(div a b)` | Arithmetic |
| `(mix a b ...)` | Adds up to 16 things |

**From the grid.**

| Piece | What it gives |
| --- | --- |
| `(geo name)` | A measurement of the note or shape the fish is on, such as `(geo h)` |
| `(anchor x y name)` | A measurement of the shape at a fixed square |
| `(reg n)` | One of the fish's stores |
| `(meter fish how)` | How loud a fish is. Use 0 for this one |
| `(dial name value low high)` | A number that lanes and loose fish can move |
| `(sequence position a b ...)` | One item from a list of up to 32 |

**Wiring and output.**

| Piece | What it does |
| --- | --- |
| `(tap n)` | Uses the output of piece `@n` again |
| `(feed n)` | The same, one moment late, so a sound can feed back into itself |
| `(out sound)` | Both speakers |
| `(left sound)` `(right sound)` | One speaker |
| `(stereo left right)` | A different sound to each |
| `(pan sound place)` | Anywhere between, from -1 on the left to 1 on the right |

**The x pieces.** 128 means full. Extra numbers multiply, then add.

| Piece | What it gives |
| --- | --- |
| `(xsaw n d)` `(xhorn n d)` | Buzzy and soft tones at 440 × n ÷ d Hz |
| `(xsquare sound point)` | Hollow tone made from the one inside it |
| `(xstring (trig) pitch 1 1)` | Plucked tone at 55 × (pitch + 1) Hz |
| `(xsmoke)` `(xdust speed)` | Hiss, and random clicks |
| `(xmount n d)` `(xswoop n d)` | Slow waves, at 0.5 × n ÷ d Hz and a little slower |
| `(xwave sound n)` `(xsalt sound n)` | Remove highs, remove lows. 18 steps doubles the frequency |
| `(xleak sound amount)` | Removes any steady push in a sound, leaving the wobble |
| `(shenv tick target ms curve ...)` | An envelope in stages |
| `(xmul sound level)` | Multiplies, with 128 as full |
| `(xmodo sound number)` | Plain multiply |
| `(xpulse tick)` `(xtoggle tick)` | A short spike, and a switch that flips at each tick |
| `(xsauce time sound)` `(xsalsa tick sound)` | Catch a value and keep it, by time or by tick |
| `(clock speed unit)` | Ticks, in `bpm`, `hz`, `ms` or `seconds` |
| `(counter clock length offset)` | Counts ticks and wraps round |

**The older set.** Numbers run from -128 to 127.

| Piece | What it gives |
| --- | --- |
| `(horn n d)` `(saw n d)` | Tones |
| `(fourses a b c d)` `(horse a b c d)` | A lopsided wave with separate rising and falling speeds |
| `(mount n d)` | A very slow wave, useful as a clock |
| `(swoop tick n d)` | A rise and fall set off by a tick |
| `(smoke)` `(shdust speed n d)` | Hiss, and a ramp that resets at random |
| `(string tick n d)` `(shzither tick d)` `(zither tick d 0)` | A plucked string, four struck in turn, and a dying tone |
| `(shcomb sound n d)` | A string set ringing by another sound |
| `(water tick damping rate)` | Four ringing drops, struck in turn |
| `(fog ...)` `(haze ...)` `(swamp ...)` | Clouds of four overlapping grains |
| `(shwave sound damping rate)` `(salt sound damping rate)` | Remove highs, remove lows, with a ring |
| `(shslew sound up down)` | Smooths, with separate speeds up and down |
| `(shpulse tick d)` `(gear tick d)` | A dying spike, and a counter |
| `(toggle tick)` | A switch that flips at each tick |
| `(togo up down a b ...)` | Steps forward or back through a list of up to 32 |
| `(ladder sound a b ...)` | Picks from a list by how high the input is |
| `(wheel up down)` | A running total that wraps round |
| `(sauce time sound)` `(salsa tick sound)` | Catch a value and keep it |
| `(worm sound)` | Follows the peaks of a sound and falls slowly |
| `(scale sound)` | Bends a value onto a musical curve, 17 steps to the octave |
| `(shpress sound attack decay threshold)` `(press ...)` | Evens out loud and quiet |
| `(shreflect sound limit)` `(return sound limit)` `(reflect ...)` | Fold a sound back on itself |
| `(shleak sound n)` | Removes any steady push in a sound |
| `(square sound point)` `(and a b)` `(xor a b)` `(modo sound n)` | Harsh, digital combinations |

Where these came from, how they differ from the originals and how they were checked is in [Synthesis.md](Synthesis.md).

### Paint numbers

In a file, white is 0 and black is 1. A colour is 2 + hue + 6 × lightness, with hues numbered red 0, yellow 1, green 2, cyan 3, blue 4, magenta 5, and lightness dark 0, normal 1, light 2. So normal cyan is 2 + 3 + 6 = 11.

### Files

A project saved from the app is a PNG picture of its grid with the whole piece stored inside, so the picture is the piece. The `.shoal` files in this guide are the same piece as plain text, and the app opens both.

Recorded sounds are stored in the file too, under `"samples"`, each with a `name`, a `rate` and its `data`, so a piece never depends on files elsewhere.

For the exact rules behind every statement here, see the [specification](Specification.md). To check or play a file without the app, see the [command line](CLI.md).
