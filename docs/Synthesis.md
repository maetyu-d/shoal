# Crosscurrent • Wanilla and Extended

Open Crosscurrent Wanilla.app and press Play. Choose **Examples → Earlier Pieces → Crosscurrent Extended** for the second patch. The original Crosscurrent and Crosscurrent Synth demos remain available. Use **Look** to watch the fish and **Nest** to edit the sound. Use Save As before switching if you want to keep edits.

The **LIVE** sliders change sound during playback. A drag makes one Undo step and updates at up to 25 Hz plus the final release. Each change uses a 128-frame crossfade. The side inspector edits a draft. Apply instrument or Revert to resume live control. Nest binds at most six sliders to the first in-range numeric leaf for each supported label. If several slots share a name, moving the slider selects its matching leaf. Double-click a header for a closer view.

## Subtractive and FM

This is the main synthesis set, at the top of **Choose operator**. It is ported from the SHLsp_extended desktop engine (same revision as below), which works in familiar units: oscillators tuned in Hz, simple filters, timed envelopes and a clock. New instruments start with the subtractive voice. Select the output and choose **Choose operator → Voices** for a ready-made subtractive or FM voice.

There is also a plain set written for Shoal, not ported, in Hz, seconds and levels from 0 to 1: `sawtooth`, `tri`, `fm`, `note`, `adsr`, `low`, `high`, `band`, `drive`, `chorus`, `reverb` and `pan`, then `super`, `hollow`, `tear`, `pluck`, `chime`, `deep`, `vowel`, `glide`, `strike`, `crush`, `phaser` and `echo`, then `send` and `sample`, then `kick`, `snare`, `hat`, `fall`, `drift`, `beats`, `morph`, `grains`, `squash`, `duck`, `tone` and `shift`. It is under **Sources**, **Drums**, **Shape**, **Control**, **Time** and **Output**, with eleven voices of its own, and is described in [the language guide](Language.md#a-voice-in-everyday-units).

* **Subtractive**: `xsaw` or `xsquare` into `xwave`, with `shenv` on the filter's Rate. Hear it in **Examples → Sounds → Night Tide**.
* **FM**: put one `xhorn` in another's Nume. The inner Mul is the FM depth, the inner Add sets the pitch. Hear it in **Examples → Sounds → Glass Keys**.

| Shoal | Source | Required inputs | Behaviour |
| --- | --- | --- | --- |
| xhorn, xsaw | horn, saw | nume deno | Triangle or saw at 440 × nume / deno Hz. Level is deno / 64, up to 2 |
| xsquare | square | inn oth | High or low by comparison. Feed it an `xhorn` for a pulse wave, and move Oth for its width |
| xmount, xswoop | mount, swoop | nume deno | LFOs at 0.5 × nume / deno and 0.35 × (nume + 1) / (deno + 1) Hz |
| xsmoke, xdust | smoke, dust | none, speed | Noise, random impulses per second |
| xstring | string | trig pitch and two reserved | Decaying sine at 55 × (pitch + 1) Hz |
| xwave, xsalt | wave, salt | inn [q] rate | Low-pass and high-pass at 30 × 2^(rate / 18) Hz. Q is accepted but has no effect, as in the source |
| xleak | leak | inn amount | DC removal |
| clock | clock | tempo unit | Counts ticks in `bpm`, `hz`, `ms` or `seconds` |
| counter | counter | clock [length offset] | Wraps a clock |
| sequence | sequence, step | clock steps... | 1 to 32 steps. Signals crossfade for 20 ms |
| xpulse, xtoggle | pulse, toggle | trig | Decaying pulse, alternating +1 and -1 |
| xsauce, xsalsa | sauce, salsa | per inn, gate inn | Sample and hold, gate |
| xmul, xmodo | mul, modo | inn, inn mod | Mul and Add chain, plain multiply |

`shenv` now also restarts on every tick of a `clock` or `counter`. Use `tap` to share one clock between a sequence and its envelopes. For a resonant filter use the Shlisp `shwave`, whose Rate also accepts `shenv`.

`tests/integration/compare_fish.py` runs 30 patches through the unmodified source engine and Shoal for two seconds each, including complete subtractive and FM voices. The maximum difference is zero. Shoal runs every input all the time, where the source pauses unselected steps and held inputs, so patches that sequence or hold oscillators can differ. The source's `fog`, `swamp`, `gear`, `togo` and `slew` are the same as `smoke`, `toggle` and `wave` there, and `water`, `haze` and `comb` are close variants, so they were not duplicated. The oscillators are not band-limited, so very high notes alias.

## Wanilla

The gated swoop shapes a filtered triangle oscillator. A saw modulates its speed. Start with **Mul** at zero, then increase it to hear the modulation. **Add** sets the centre increment. **Nume** and **Deno** control the saw's increment and turning limit. Try changing the filter's **Rate** while holding **Q** fixed. Larger Q values here mean more damping.

Choose operator → Shlisp exposes the following ports. Literal inputs are signed byte controls, truncated and clamped to −128…127 then shifted left eight bits. Nested signals are normalised Q15. Additional arguments alternate multiply and add. Zero is available as a Shoal literal. Rates follow the sample clock.

| Shoal | Shlisp | Required inputs | Behaviour |
| --- | --- | --- | --- |
| horn | horn | nume deno | Triangle with reflected overshoot |
| saw | saw | nume deno | Saw with signed wrap at the limit |
| swoop | swoop | trig nume deno | Triggered bipolar pyramid |
| shwave | wave | inn q rate | Low-pass integrator output |
| salt | salt | inn q rate | High-pass residual |
| shslew | slew | inn upp don | Separate upward and downward steps with a dead zone |
| gear | gear | trig deno | Signed edge counter |
| shpulse | pulse | trig deno | Triggered decaying pulse |

The sh prefix avoids collisions with existing Shoal operators. The [Fish palette](https://github.com/pblasser/shbobo/blob/652fa52ce0e46e027d601f3a3ad5d82889b6f8d6/sorce/fish/juliaTokes.txt) and [Shlisp opcode table](https://github.com/pblasser/shbobo/blob/652fa52ce0e46e027d601f3a3ad5d82889b6f8d6/sorce/shlisp/tokes.c) supplied names and slot order. The signed branches of [Shmat](https://github.com/pblasser/shbobo/tree/652fa52ce0e46e027d601f3a3ad5d82889b6f8d6/sorce/shmat) supplied the algorithms in wanilla10trango, 30swoop, 70philt, 90slewhel, A0pulse and MACK. Shoal keeps per-node state instead of shared hardware slots. It uses its own routing, sample rate, expression syntax and scheduling. No USB compiler, unsigned mode or device timing emulation is included.

## More Shlisp operators

These complete most of the Wanilla palette. Inputs follow the same rules as above, and extra arguments still alternate multiply and add. They were ported from revision 0bb75845bf951015bbfbabb5dbc4ae91d8e1cba4 of the same repository. Choose **Examples → Sounds → Undertow** (or launch with `--undertow`) to hear strings, grains and water drops driven by one `togo` sequence.

| Shoal | Shlisp | Required inputs | Behaviour |
| --- | --- | --- | --- |
| smoke | smoke | none | Noise |
| shdust | dust | speed | Ramp that resets at random heights |
| mount | mount | nume deno | Very slow triangle, useful as a clock |
| fourses | horse | upnu dnnu upde dnde | Triangle with separate slopes and signed limits |
| fog, haze, swamp | same | trig swnu swde honu hode | Four overlapping grains: triangle, saw, or triangle swept by its envelope |
| string | string | trig nume deno [fb] | Plucked string. Larger Deno is lower |
| shcomb | comb | inn nume deno [fb] | The string, excited by an input |
| shzither | zither | trig deno | Four plucked strings, struck in turn |
| water | water | trig q rate | Four resonators, struck in turn. Larger Q damps more |
| toggle | toggle | trig | Flip-flop |
| togo | togo | uptrig dntrig steps... | Sequencer, 1 to 32 steps, wrapping both ways |
| ladder | ladder | inn steps... | Picks a step by input level |
| wheel | wheel | upp don | Accumulator that wraps |
| sauce, salsa | same | per inn, trig inn | Sample and hold by period or trigger |
| worm | worm | inn | Peak follower with a slow linear fall |
| scale | scale | inn | Equal-tempered curve, 17 steps to the octave |
| shpress | press | inn att dec thresh | Compressor whose gain is Thresh minus the envelope |
| shleak | leak | inn nume | DC removal |
| shreflect, return | reflect, return | inn oth | Waveshapers. Reflect keeps the original's jump at the limit |
| and, xor | same | inn oth | Bitwise on 16-bit values |
| square | square | inn [oth] | High while Inn is above Oth, or above zero |
| modo | modo | inn mod | Multiply by a small whole number |

A tuned string repeats every 8 × Deno samples when Nume is 1 and Deno is a constant. In Nest, right-click a `togo` or `ladder` to add or remove steps.

Differences from the Shnth: every input runs all the time, where the original skips unselected steps and unsampled inputs. Noise starts from the project seed instead of zero, so two noise sources differ. An unused grain slot plays its first trigger, where the original drops it. Not ported: `melody` and the hardware inputs, plus the output, `srate`, `bend` and `jump` commands, which Shoal's own routing and fish replace.

The tests compare short integer sequences worked out from the Shmat source, and run the longer-lived operators for range and decay. No physical Shnth was used.

## Extended

This patch uses the separate [SHLsp_extended desktop preview](https://github.com/maetyu-d/SHLsp_extended/blob/a0f0c62a745c25996c160fd8744f12937a186612/Source/AudioPreviewEngine.cpp). Choose operator → Extended to reuse its operators. Each branch is mono. Route branches through stereo for independent channels.

* **horse** uses four ratio controls to set frequency and asymmetry. Compare equal Up and Down with 80 and 40.
* **press** follows the input level with separate attack and decay controls. Lower Threshold for stronger compression.
* **reflect** rectifies and folds at the selected threshold.
* **zither** produces a decaying sinusoid on a rising trigger. The third argument is reserved, following the desktop implementation.
* **shenv** takes a rising trigger, followed by target, milliseconds and curve triples. The example uses a logarithmic attack, linear decay and cubic tail. Curve numbers 0, 1, 2 and 3 select linear, cubic, logarithmic and step. Each duration is limited to 60 seconds. In Extended multiplier slots, level 128 is unity.

The desktop comparison used the source evaluator cases extracted from commit a0f0c62, with the same rising-edge timing, 48 kHz sample rate, three envelope stages and horse → press chain. Over 96,000 mono values the maximum absolute difference was zero. This check covers that configuration only. The Wanilla checks use expected integer sequences and the Shoal integration tests. No physical Shnth was used.

Projects use the Shoal file format. The experimental standalone 0.1.4 FM operators have been superseded. Use the earlier build for projects depending on those operators. Live edits keep full project snapshots for replay, so long sessions can grow the recording.
