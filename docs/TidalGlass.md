# Tidal Glass

Open **Tidal Glass.app** and press **Play** at a low listening volume. The row above the instrument tree switches between four sounds. Try changing presets as the fish cross the grid. The switches change six parameters together and keep the simulation running. Undo returns to the preceding setting.

| Preset | Listen for | Try this |
| --- | --- | --- |
| Tidal Glass | A short pluck against a moving, filtered tone | Reduce FM depth to zero, then raise it slowly. |
| Hollow Reed | A stronger asymmetric oscillator and a softer filter | Move Asymmetry toward 40 to equalise the two slopes. |
| Fracture | Deep modulation and a bright, short attack | Lower Filter from 86 to 12. |
| Afterglow | A long, wide tail | Move Spread s from 0.075 toward 0.001, then shorten Tail ms. |

## Explore

* **Look** shows the original Crosscurrent grid. The upper fish triggers the sound. The lower one samples its RMS level and paints a yellow or blue indicator. **Nest** returns to the instrument.
* Select a branch header and click **Focus** to see its inputs. **Show all** returns to the stereo root. The LIVE sliders commit immediately. Inspector changes wait for **Apply instrument**.
* **Body** sets the extended oscillator layer's level. **FM depth** changes the strength of the saw modulation driving horn. **Filter** is the Wanilla rate control. **Asymmetry** changes both shape and pitch. **Tail ms** controls the final envelope segment. **Spread s** delays the shared signal on the right.
* Use **File → Save As** to save a variation. **Examples → Sounds → Tidal Glass** reloads the original patch. Presets leave unrelated edits intact. Changing an operator used by the panel can return Nest to ordinary automatic controls.

## Signal path

A Wanilla saw modulates horn. The shwave low-pass filter shapes the result and swoop supplies a bipolar contour. The second layer mixes horse with a folded copy of horn, then uses press and the Extended three-stage envelope. Zither and shpulse add the short transient. The right channel combines a delayed left mix, the body layer and a salt high-pass branch. Gear counts gate edges and shslew smooths its influence on that branch.

The patch uses all 13 ported operators. It runs inside Shoal and does not require a Shnth. The panel is specific to this demo in version 0.1.6. Earlier versions may open the project without its presets.
