# Controls

The FM-1's panel as npiq FW-1 uses it (HANDOFF 5.5.5). Names are fm1-base's (`plat.h`: `B_*`, `EN_*`), as the
simulator scripts use them. The **Now** column says what works in the current build (plan 03-03). Everything
else arrives with the phase named.

## Encoders

| Control | Meaning | Now |
|---|---|---|
| SELECT (top left) | **TIME** DEVIATION of the focus TRACK: DRAG, 1 ms per detent | yes: the pattern's DRAG, heard from the next hit, held to ±half a step; KNOB 1's column shows the value |
| PRESETS (bottom left) | **PITCH** DEVIATION of the focus TRACK (cents) | value kept (±50); no screen yet (phase 4) |
| ALGORITHM (bottom right) | **SIGNAL** DEVIATION of the focus TRACK (WEAR %) | value kept (0–100); no screen yet (phase 5) |
| SEL held + SELECT | choose the focus TRACK (the printed meaning) | yes |
| SEL held + PRESETS / ALGORITHM | pattern / sound (the printed meaning) | phase 3 / 4 |
| MASTER | volume, after the limiter | yes: the platform passes it to the render |
| KNOB 1–4 on the STAGE | DRAG, JITTER, length, div of the focus TRACK | yes: they edit the pattern the render plays (JITTER 0–100 %, length 1–64, div 1/32 1/16T 1/16 1/8T 1/8 1/4); big digits, back to the label 800 ms after the last turn |

The encoders have no end stops, so there is no jump and no soft takeover. One detent is one unit (1 ms, 1 cent,
1 %). Acceleration comes later (phase 7).

## Buttons

| Button | Meaning | Now |
|---|---|---|
| HOME | STAGE; hold for help | STAGE is the only screen (phase 7) |
| ENV / LFO / FX / EDIT | TIME / PITCH / SIGNAL / SOUND of the focus TRACK | phases 3–6 |
| GLO | SETUP | phase 7 |
| PLAY | start / stop the pattern | yes: from step 0; a stop lets the sounds ring out |
| REC, SAVE, SEQ | as printed; SAVE held = undo; SEQ toggles KEYS / STEPS | phases 3 and 7 |
| OCT− / OCT+ | octave, page in STEPS, back / confirm in SETUP | phase 3 |
| ARP held | LAYER: glitch gestures on TAPE | phase 6 |
| REC held | LAYER: erase / silence | phase 3 |
| SEL held | LAYER: focus and mute on the black keys, printed meaning on the encoders | focus on SELECT only |

## Keys

**KEYS** mode plays the focus TRACK with velocity. **STEPS** mode makes the 16 white keys the steps of the
page, and the black keys choose TRACK 1–4 (OP1–OP4), SCENE a/b (OP5/OP6), and the step type (MONO, POLY,
RICOCHET). Both modes arrive in phase 3. HANDOFF 5.5.5 has the full map.

## Checked by

`app/npiq/tests/controls.txt`, run by `make test` (`make app-test`), with `tests/check_app_sim.py controls`
checking the screenshots.
