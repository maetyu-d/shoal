# Tidal Glass Noise

Open **Tidal Glass Noise.app** and press Play. Select Solo on a row. Start with depth at zero to hear the sustained preset. Raise depth, switch between Stepped and Continuous, then increase smoothing. Use All to hear all four sources together.

| Control | Range | Effect |
| --- | --- | --- |
| FM depth | 0–400 Hz | Maximum bipolar deviation around the horn's nominal 440 Hz centre. The internal saw also modulates that oscillator. Horse and zither follow the same proportional deviation. |
| Noise rate | 120–6,000 Hz | Rate at which the noise generator draws new target values. |
| Smoothing | 0–20 ms | One-pole smoothing time. Zero bypasses smoothing. |
| Stepped | Hold | Retain each random value until the next update. |
| Continuous | Interpolate | Move linearly between successive random values. |

The thin meter shows instantaneous frequency deviation. The four independent sources keep their own settings and Solo state while each moves to the next preset every eight seconds. All four sources refresh at the 32-second boundary. Next swap skips to the next pass. Restart resets the transport position. It does not rewind the random generator.

This build uses sustained versions of the Tidal Glass signal graphs. An amplitude follower replaces the one-shot swoop and the extended envelope holds a sustain level. Modulation amount, filter rate, oscillator asymmetry and the follower's release drift within bounded ranges. Depth zero removes the additional frequency noise, while the preset's original internal modulation and timbre drift continue. There is no note sequencer, scale quantisation, recording playback or Sound dependency. The previous Quartet build remains separate.
