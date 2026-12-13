# Controls

The FM-1's panel as npiq FW-1 uses it (HANDOFF 5.5.5). Names are fm1-base's (`plat.h`: `B_*`, `EN_*`), as the
simulator scripts use them. The **Now** column says what works in the current build (plan 03-04). Everything
else arrives with the phase named.

## Encoders

| Control | Meaning | Now |
|---|---|---|
| SELECT (top left) | **TIME** DEVIATION of the focus TRACK: DRAG, 1 ms per detent | yes: the pattern's DRAG, heard from the next hit, held to ±half a step; KNOB 1's column shows the value. With a step held in STEPS: its time lock (below) |
| PRESETS (bottom left) | **PITCH** DEVIATION of the focus TRACK (cents) | value kept (±50); no screen yet (phase 4) |
| ALGORITHM (bottom right) | **SIGNAL** DEVIATION of the focus TRACK (WEAR %) | value kept (0–100); no screen yet (phase 5) |
| SEL held + SELECT | choose the focus TRACK (the printed meaning) | yes |
| SEL held + PRESETS / ALGORITHM | pattern / sound (the printed meaning) | PRESETS: phase 7. ALGORITHM: yes, the KIT's focus instrument for step entry (kick … click); KNOB 1's column shows its number and name |
| MASTER | volume, after the limiter | yes: the platform passes it to the render |
| KNOB 1–4 on the STAGE | DRAG, JITTER, length, div of the focus TRACK | yes: they edit the pattern the render plays (JITTER 0–100 %, length 1–64, div 1/32 1/16T 1/16 1/8T 1/8 1/4); big digits, back to the label 800 ms after the last turn |
| a white key held (STEPS) + SELECT or KNOB 1 | the step's **time lock**, 1 ms per detent | yes: that step alone moves (every instrument on it, on the KIT); DRAG + lock is held to ±half a step, so the knob stops where the sound stops; 0 removes the lock; a 17th lock on a TRACK is refused ("full" for 800 ms) |
| a white key held (STEPS) + KNOB 2 | the step's **chance**, 1 % per detent, 0–100 | yes: the dot's fill follows (full, half, hollow) |
| a white key held (STEPS) + KNOB 3–4 | nothing (blank labels) | yes |

The encoders have no end stops, so there is no jump and no soft takeover. One detent is one unit (1 ms, 1 cent,
1 %). Acceleration comes later (phase 7).

## Buttons

| Button | Meaning | Now |
|---|---|---|
| HOME | STAGE; hold for help | STAGE is the only screen (phase 7) |
| ENV / LFO / FX / EDIT | TIME / PITCH / SIGNAL / SOUND of the focus TRACK | phases 3–6 |
| GLO | SETUP | phase 7 |
| PLAY | start / stop the pattern | yes: from step 0; a stop lets the sounds ring out |
| SEQ | toggles KEYS / STEPS | yes: lit in STEPS; the app boots in STEPS |
| REC | real-time recording | REC alone: nothing yet (plan 03-05) |
| SAVE | save; held = undo | phase 7 |
| OCT− / OCT+ | octave, page in STEPS, back / confirm in SETUP | yes in STEPS: the 16-step pages of the focus TRACK, up to its length, no wrap |
| ARP held | LAYER: glitch gestures on TAPE | phase 6 |
| REC held | LAYER: erase / silence | REC held + a white key (STEPS): clears that step's time lock, the step stays on; nothing is red |
| SEL held | LAYER: focus and mute on the black keys, printed meaning on the encoders | focus on SELECT only |

## Keys

**KEYS** mode plays the focus TRACK with velocity: plan 03-05 (until then the keys do nothing in KEYS, and every
key light is off).

**STEPS** mode (plan 03-04, `app/npiq/steps.c`) is step recording: the keyboard writes the pattern.

| Key | Meaning |
|---|---|
| white key 1–16 | the step of the page. It toggles **at the release**, for the focus TRACK (on the KIT, the focus instrument's bit), unless an encoder turned while it was held: a hold is a lock gesture |
| white key held | the held step: SELECT / KNOB 1 its time lock, KNOB 2 its chance (above). Only the first key held counts; a TRACK, page, mode or instrument change ends the hold with no toggle |
| OP1–OP4 | the focus TRACK |
| MONO / the last black key (no legend) | the step type: plain, or **RICOCHET**. A step of the other type converts (stays on); the same type turns it off |
| OP5, OP6, PIT, GLO, POLY | nothing yet (SCENES phase 7, POLY phase 4) |

Rules: a step past the TRACK's length is ignored. A step that goes fully off loses its time lock (a TRACK has 16).
TRACKS 1–3 steps get note 60, velocity 100: sequenced and drawn, silent until phase 4. Keys pressed in one frame
are taken releases first, then presses, in key order. Every press is kept, in order, until the handover takes it
(32 at most; the LEDs and the LANE show it at once).

**Key lights in STEPS** (three levels): bright = the playhead's step on this page; mid (`plat_lights_mid`) = a step
that is on (KIT: the focus instrument plays it); dim (glow) = a beat guide on steps 1, 5, 9, 13; off past the
length. Black keys: the focus TRACK's OP and the entry type bright, the other three OPs and the other type dim.
HANDOFF 5.5.5 has the full map.

## Checked by

`app/npiq/tests/controls.txt` and `app/npiq/tests/steps.txt`, run by `make test` (`make app-test`), with
`tests/check_app_sim.py controls` and `steps` checking the screenshots and the lights; the STEPS model alone in
`tests/test_steps.c`.
