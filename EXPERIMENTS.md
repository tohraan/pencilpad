# Improvement loop log
Session 1 only. Letters: 78, each scored by a model that never saw that round of 26. Words: 10, never trained on. Three seeds each.

| Round | Change | Letters first | Top three | Words first (of 10) | Decision |
|---|---|---|---|---|---|
| 0 | simulated letters only | 64% | 80% | 0, 0, 0 | baseline |
| 1 | learn from own letters | 86% | 94% | 0, 2, 2 | keep |
| 2 | no trimming | 79% | 91% | 1, 0, 0 | reject |
| 3 | teach non-letters (on untrimmed) | 75% | 91% | 1, 1, 0 | kept only as part of round 5 |
| 4 | strokes used per letter (on untrimmed) | 75% | 91% | 2, 1, 2 | keep |
| 5 | read trimmed and untrimmed together | 85% | 96% | 4, 5, 4 | **best so far** |
| 6 | trimmed only, rest as round 5 | 84% | 97% | 3, 4, 3 | reject |

Best: `python3 loop.py "name" per=300 view=both junk=4000 gp=1`
Caveat: rounds 2-6 were chosen on the same 10 words, so expect some of the word gain to shrink on new writing.
Known causes left: f/d, k/b/x, y/g, e/a mix-ups (only 2 training examples per letter in each test); "work" was recorded as 2 strokes, so letters ran together.
Next: session 2, rerun rounds 1, 5 and 6 with ses=1,2; then split run-together strokes; then model.h, the app and typing.
Export a session: `./PencilPad --strokes practice/session-N.csv > data/sN.csv`, and with `HC=0 TC=0 TURN=0` in front to `data/sN-notrim.csv`.
