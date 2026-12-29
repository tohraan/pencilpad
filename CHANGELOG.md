# Changelog

## 0.2.0 (2026-12-29)

Smoother ink and a steadier app. The checks use simulated writing and old recordings; hands-on testing on a real trackpad has only just begun.

- New smoothing (`Smooth.h`): in simulation 13 of 19 everyday measures are better and 1 is worse. Unwanted turning fell from 182 to 78 degrees a stroke. Where strokes start is still about 7.6 mm off
- The finished stroke is exactly the line you saw while drawing; quick taps stay as dots
- Writing right after the finger lands: 2.6 mm off instead of 14.5 (simulated)
- Strokes survive short finger dropouts and brushes of the writing hand
- The box is placed once and moved with B; fewer hints while writing
- Ink is saved and comes back; ink made while a password field is active is not saved
- Handles sleep, user switching, display changes, a lost permission and a second copy; the click comes back after a force-quit
- Fixed: Mark mode could crash on a page with no ink; an unknown option opened the live trackpad
- Experiment, off by default: writing with no finger down (`NOFINGER=1 ./PencilPad`)
- `eval/run.sh` scores the ink of any version

## 0.1.0 (2026-12-14)

First public version. Experimental.

- Mark, Draw and Type modes over any Mac app
- Apple Pencil tracking with a finger resting in a corner, with the finger's weight change taken out of each stroke
- Marker at the end of the last stroke, Pencil tip dot and tracking light
- Handwriting reader for small letters, trained on your own writing; the app works without one, in Mark and Draw
- Practice sessions, training, held-out scoring, and `test.sh`
