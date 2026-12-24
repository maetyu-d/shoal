# Tidal Glass Quartet

Press Play for four live Shoal graphs. Every eight seconds each melodic line takes the next preset. At 32 seconds all four return to the original assignment. Solo follows a line through the changes. Next swap skips to the next pass. Restart jumps to the beginning.

The app contains note events only. Four Sound-generated phrases were transcribed at 20 ms resolution. The sieve reduces the pitches modulo 12 and keeps 0, 2, 4, 5, 7, 9 and 11. Other notes become rests. These phrases repeat, with no fresh random draws during playback. Actual timbres include pitch modulation.

The Quartet view is separate from Nest. It loads the four preset parameter sets from the included Tidal Glass project at build time. Pitch scaling applies to the horn, horse and zither oscillators. The modulation sources and envelopes retain their preset rates. Rebuild from the Shoal sources and launch with --quartet to open this view.
