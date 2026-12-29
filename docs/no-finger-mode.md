# No finger as the normal mode: design, not built
Goal: turn writing on, write with the Pencil, use a finger as a mouse in between. No resting finger. For `Ink.h` and `Type.h`; `NoFinger.h` already tells strokes from finger pushes.

**One rule carries it all:** a touch means mouse, a push without a touch means Pencil. The Pencil never moves the pointer, because macOS sees no touch.

| Question | Today, resting finger | No finger |
|---|---|---|
| Where the box goes | at the pointer when the finger settles | at the pointer when the first stroke is accepted (8 readings, about 65 ms, no touch). It then stays, so a word is not torn apart. It moves only if a finger has moved the pointer over 6 points since, or another app comes to the front |
| Holding the pointer | event tap holds it while the finger rests | nothing to hold while no finger is down. During a Pencil stroke, and 0.3 s after it, swallow mouse events; a touch ends that at once |
| The click | off from the finger's landing until it lifts | **step 1:** leave it on and swallow the mouse-down that comes with no touch in the last 0.15 s. **step 2**, only if the buzz spoils the ink (the trackpad's click costs about 55 ms of readings): off while a Pencil push goes on, back on 0.3 s after it or at the first touch |
| Keys (undo, colours) | only while the finger rests | need Control-Option with the letter, or plain typing would be eaten |
| End of a word in Type | the finger lifts | Pencil up for 1 s, or a touch |
| Old way | - | a finger resting in a corner keeps working as now, and stays the better choice for long strokes |

**Order to build:** 1. draw in the box without a finger, behind the setting; 2. swallow the Pencil's click; 3. ending a word; 4. switching the click, only if needed.

## Risks
1. **Clicks of the user go missing.** The trackpad looks away when idle and may notice a finger up to 68 ms, sometimes 133 ms, late. So a fast click after a rest could look like a Pencil push. Never drop such a click: hold it for 0.15 s and pass it on if a touch shows up. Test: 200 ordinary clicks, none lost.
2. **The Pencil clicks what lies under the pointer.** Firm writing (200 to 370 units) is hard enough to click. Not yet known whether macOS sends the click with no touch. Test this before anything else, over an empty desktop.
3. **The writing hand.** A palm on the trackpad is a touch, so ink stops (it happened in the first test). Show "lift your hand". There is no fix in software so far.
4. **Click left off after a crash.** The same danger as today, but step 2 would switch it far more often. Another reason to try step 1 first.
5. **Holes and late starts.** Readings stop for 68 ms about every half second of pushing. Bridged with a curve, so a sharp corner inside a hole is rounded, and an end inside one is lost.
6. **Whole strokes may be missed after a long rest.** Unknown; the beeps in `--alone2` decide.

**Go ahead if** `--alone2` shows all three beeps answered, 90% of strokes drawn and 80% like the finger-held ones. If beeps are missed, keep the resting finger as the normal mode.
