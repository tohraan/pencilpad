# Improvement loop log
All numbers come from one writer on one MacBook Air. The recordings are private and not in this repository.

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
| 7 | three networks vote (bundled with cheap unknown words) | 88% | 97% | 3, 1, 2 | keep voting, reject cheap unknown words |
| 8 | voting, unknown words costly | 88% | 97% | 4, 4, 3 | keep |
| 9 | word frequency counts more (0.35 to 0.85-1.0) | 88% | 97% | 7, 6, 6 | keep |
| 10 | word list filtered by the Mac spell checker | 88% | 97% | 6, 7, 6 at 0.85 (8 in top three) | **best so far**, now the default in model.py |

Sessions 1 and 2 together: 151 letters (five mislabelled items of session 2 left out), 19 words, 20 from round 13. Same rule: never scored by a model that saw them.

| Round | Change | Letters first | Top three | Words first | Decision |
|---|---|---|---|---|---|
| 11 | both sessions, round 10 settings | 91% | 99% | 11, 12, 12 of 19 | baseline |
| 12 | pen's route added to the picture (path=32) | 95% | 99% | 14, 12, 11 of 19 | keep |
| 13 | finger weight change taken out of strokes (SET=fix) | 94% | 99% | 13, 14, 13 of 20 | keep: same reading within noise, cleaner ink |
| 14 | also learn letters cut out of other words (inword=2.5) | 94% | 99% | 13, 13, 13 of 20, top three 15 instead of 16 | reject for now; try again with the 60 word session |
| 15 | three times more variants of each own letter (per=900) | 95% (143, 143, 143) | 99% | 14, 13, 15 of 20 | keep: gain is inside the noise, but nothing worse and the app is no slower |
| 16 | network twice as wide (hidden=400) | 93% (141, 142, 139) | 99% | 13, 13, 14 of 20; wrong characters 28, 26, 18% | reject |
| - | nearest own sample as an extra voter, weight picked on one session and scored on the other | 144 of 151 against 142 | 99% | not run | reject: two letters is inside the noise |

Round 13 rescored with error rates: wrong characters in words 26, 23, 26%, wrong words 35, 30, 35%. On 151 letters a difference under about 5 is chance, so more rounds on these recordings cannot show a real gain; the next step is more writing.

Before round 11, the session 1 model was scored once on all of session 2, unseen: letters 55 of 78, words 7 of 10.

Best: `python3 loop.py "name" ses=1,2` (defaults in model.py; corrected strokes from data/fix, made with `--refix`, are the default data). App reader checked against the trainer on 2026-12-14: 88 of 88 items give the same answer.
Caveat: rounds 2-10 were chosen on the same 10 words, so expect some of the word gain to shrink on new writing.
Known causes left: f/d, k/b/x, y/g, e/a mix-ups (only 2 training examples per letter in each test); "work" was recorded as 2 strokes, so letters ran together.
Next: session 2, rerun rounds 1, 5 and 6 with ses=1,2; then split run-together strokes; then capitals, digits, punctuation.
**Session 1 cannot be exported again:** its raw readings were overwritten on 2026-12-13 when a check was run on the real file. Its strokes are safe in `data/`.
After a new session: `train/prepare.sh N`, then in `train/`: `python3 loop.py "name" ses=1,2`, `python3 export.py 1,2`, `python3 parity.py 2`, then `./build.sh`.

# Ink over any app (Ink.h)
Replay check: `./PencilPad --inktest practice/session-N.csv [sheet.png]`. Plays a recording through the live path, finger included.

| Round | Change | Result | Decision |
|---|---|---|---|
| 1 | show the untrimmed stroke if trimming left under 80% of it | lead-in lines back on l, i, j, n, x | reject |
| 2 | always the trimmed stroke | clean, but two d lost the bowl, one y its arm | reject |
| 3 | untrimmed only if the trimmed-off start is over 8.5 mm and bends (length over 1.4 x its span) | d, q, y restored, few stray hooks | keep |
| 4 | finger must land on an empty trackpad and not slide 4 mm | session 2: 5 of 15 letters got no ink | reject |
| 5 | finger may land as another touch lifts, and may slide until it rests for 0.12 s | 15 of 15 letters have ink; 37,853 normal touch readings triggered nothing | keep |
| 6 | finger weight change worked out and taken away near landing and lifting (`steady`) | traced strokes: start error 6.00 to 5.49 mm, end middle 2.32 to 2.18 mm; wobble worst tenth 0.532 to 0.542 mm | keep: false lead-in lines gone |
| 7 | same correction on the live stroke | 173 strokes, none without ink, slowest step 0.2 ms | keep |

Rounds 1-3 were judged by eye on session 1. `--learntest` writes a made-up session, so it now refuses a file that exists.

# Smooth ink (Smooth.h), 2026-12-28 and 29
Scored with `eval/run.sh`. Simulated strokes with a known true path, held-out seeds unless marked (t) for tuning seeds; recordings are the traced shapes and practice items, and were used for tuning too. Brackets: 99% range of the change. Start values: extra turning 172 degrees, corner cut 2.18 mm, finished against live 1.69 mm.

| Round | Change | Simulated | Recordings | Decision |
|---|---|---|---|---|
| 8 | Kalman/RTS smoother, noise from push, Student t, instead of the exponential average | (t) turning 182 to 165 [-27, -10], corner 2.34 to 2.22 [-0.16, -0.08], lag 18.8 to 14.8 ms; start error 7.37 to 7.61 | traced ends 8.8 to 7.6 mm (first harness version) | keep |
| 9 | same, one firmness at every speed | small letters: turning 120 to 175 | traced turning 1006 to 1292 | reject, slow lines were jagged |
| 10 | fast finger weight change as an unknown in the smoother | (t) turning 165 to 64 [-107, -79], distance 3.03 to 2.97 [-0.07, -0.03]; small corners 2.23 to 2.35 | jitter is 3 to 4 times larger towards the finger than across it; traced wobble 0.054 to 0.040 mm | keep |
| 11 | same, change remembered for 0.2 to 5 s | better on every simulated measure | letters bent, traced corners 1.0 to 5.5 mm off | reject |
| 12 | live and finished stroke through one function; tap kept as a dot | finished against live 1.46 to 0; lag +2 ms; taps drawn 6 to 13 of 14 | same, 3.3 mm to 0 on traced | keep |
| 13 | corner-aware looseness | (t) corners same, turning +5 [+2, +9] | traced turning +29 | reject |
| 14 | finger weight learned straight after landing (`forceX`) | writing within 1.5 s: 16.2 to 2.5 mm off [-15.7, -11.1]; the rest unchanged | weight off by 69 to 5 units (worst tenth, first 1.5 s), 74 to 29 (1.5 to 4 s) | keep, also changes the reader's input |
| 15 | give back weak starts and ends that carry on the line | (t) start 7.58 to 6.24, but shape 0.85 to 0.94, false ink +1.8 mm | traced distance +0.11 | reject |
| 16 | finger assumed 3 to 9 units lighter while the pen is down | (t) distance 2.69 to 2.33 | traced corners 0.39 to 1.2, missing 17 to 21% | reject: the simulator assumes that lightening |
| 17 | readings choose how firmly a line is smoothed; finger change kept 0.1 s | distance 2.93 to 2.89 [-0.05, -0.02], corner 2.07 to 2.01; turning 56 to 74; quick loops of 2 to 5 mm keep 78% of their width, was 55% | ink against readings 0.39 to 0.25 mm on practice | keep |
| 18 | long bent start comes back reading by reading, not whole | same | hooks gone from a, s, v; d, q, g keep their bowl; traced ends 7.75 to 6.98 mm; jumps over 6 mm 0.077 to 0 | keep |
| 19 | the same for every start, stricter | (t) start 7.55 to 6.51, shape 0.82 to 0.86, false ink +0.9 mm | traced distance +0.04, small hook on a d | reject |
| 20 | curve between readings instead of straight pieces | slow mode corner 2.02 to 1.98, turning 49 to 58; else under 0.02 mm | straight piece across the click gone from s | keep |

All kept rounds together, held out: distance 3.02 to 2.89 mm, shape 0.85 to 0.80, turning 172 to 75, corner 2.18 to 2.01, lag 19.6 to 16.6 ms, 13 measures better and none worse; start error unchanged at about 7.7 mm. Slow mode lag 22.9 to 24.7 ms.
Rounds 10 and 19 hid faults the scores did not show (flattened small loops; a first, stricter 19 lost the bowls of d, q and g): draw the recorded letters old against new before keeping a round.

# Writing with no finger down (NoFinger.h, off by default: `NOFINGER=1 ./PencilPad`)
**Simulated**: one writer's finger-held strokes put through the trackpad's fading rule, with leftovers like those estimated from 30 real Pencil-only pushes. Tuned on session 1 (138 strokes), scored on session 2 (152 strokes, three noise seeds). A stroke is good if it is drawn, loses 5 mm or less at each end, has no hole over 70 ms, and 9 of 10 of its points are within 3 mm.

| Round | Change | Good strokes, usual push | At 40% push | Decision |
|---|---|---|---|---|
| 0 | earlier study: 33% keep their ends, leftover ignored | - | - | wrong yardstick: 4 readings of false lift-off line counted as writing. On what the app keeps, 86% do |
| 1 | add back the fade, leftover taken as 0 | 66%, 11% drawn wrong | 44%, 29% drawn wrong | baseline |
| 2 | solve three leftover numbers for the smoothest path | below round 1 on session 1 | - | reject: squeezing the path together looks smooth |
| 3 | one number along the last place, squeezing made neutral, ends carried on 40 ms, wide error bars not drawn | 73% (67 to 79), 2% drawn wrong | 36%, 5% drawn wrong | keep |
| 4 | round 3, and the hand pushes 60 units/s harder as it writes | 78% | 44% | a habit to try |

Strokes under 0.3 s 95%, over 1 s 43%. At a quarter of the usual push 10%. **Real**: 15 old recordings with 1,693 finger landings gave no ink within 0.4 s after or 0.12 s before a touch.
`python3 train/alone.py logs/alone-NNN.csv` judges the recording that decides this.

**Correction, 2026-12-29.** The first real recording and the old ones show something the simulation above left out: without a touch the readings stop for 68 ms, sometimes 133, about once per half second of pushing, and a push after a rest is noticed up to 68 ms late or more. With a touch: none in 27,000 readings. With this added, round 3 falls from 73% to 48%.

| Round | Change | Good strokes, usual push | At 40% push | Decision |
|---|---|---|---|---|
| 5 | wait 0.15 s for a push that vanished while firm, bridge the hole, let the fading run on through it, allow for a late start | 57% (51 to 64), 3% drawn wrong | 23%, 4% drawn wrong | keep |
| 6 | a tap is one dot: a hardly moving push under 0.16 s | made-up taps drawn 57 to 87%, middle error 1.5 to 2.6 mm | - | keep |

**Real recording** (one writer, 5 letters, no finger, compared with the same five with a finger): c 3.3, l 0.8, o 1.0, s 1.0, z 0.7 mm after moving and resizing, so 4 of 5 within 3 mm. 6 of 10 taps drawn, none before. The dot rule was made after looking at these taps, so they do not judge it.
**Leftover:** the rule "a tenth remains" is within 10 units in 8 of 15 measurable old pauses; the new recording has only 2 measurable ones.
Mouse safety again, real: 1,703 finger landings in 16 recordings, no ink within 0.35 s after or 0.15 s before a touch.
