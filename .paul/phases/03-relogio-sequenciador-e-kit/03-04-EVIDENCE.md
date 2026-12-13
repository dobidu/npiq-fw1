# 03-04 Evidence — STEPS: the keyboard writes the pattern

Host and fm1-base's host simulator only. Nothing was installed or written to the FM-1 (`make app-device` built the
package; it was not installed). `core/` is unchanged (`git diff --stat core/` empty).

## Final run

| Command | Exit | Key lines |
|---|---|---|
| `make test` | 0 | test_core 69/0, test_ui 84/0, test_seq 115/0, test_kit 26/0, test_engine 137/0, test_live 31/0, **test_steps 149/0** on gcc and clang. Probe golden `d065e8d6…` and KIT golden `8f882216…` unchanged; engine instrument mode = KIT golden in every block size; ui goldens unchanged (5 scenes). Simulator: `stage`, `audio`, `controls`, **`steps`** scripts pass; png, audio, controls and **steps** checks pass |
| `make sanitize` | 0 | every test on both compilers (ASan + UBSan + float-cast-overflow), test_steps included |
| `make target` | 0 | core symbols ok; **`sizeof(npiq_engine)` on the target 12 392 B** (unchanged) |
| `make cost` | 0 | render, instrument mode: 379 832 cycles/block = 1 483.7/frame, × 2 = **2 967.4 of 2 980** (unchanged) |
| `make app-device` | 0 | fm1-base checks ok; **app RAM code 17 304 B in 26 functions** (unchanged); image 106 416 B; "built, NOT installed" |
| budget doc check | 0 | 35 rows match `core/budget.h` |
| `make demo-steps` | 0 | `build/app/steps/`: play.wav, 11 shots, leds.txt; `dropped 0`, `refused 0`, `queued 0` |
| `git diff --stat core/` | — | empty |

## Acceptance criteria

| AC | Evidence |
|---|---|
| AC-1 STEPS mode and pages | `test_boot`: boot STEPS, page 0, kick, MONO; SEQ → KEYS: a white key queues nothing, every key light off; SEQ → STEPS. `test_length_and_tracks`: OCT+ to page 1 of a 20-step TRACK, no page past the end, clamp at 0; a length cut puts the page on the last one. Simulator `steps.txt`: `mode` 1 → 0 → 1, the leds line in KEYS all `.`; KIT length 32: OCT+ → page 1, OCT+ again stays 1 (`page2.png`); REC tapped alone: `queued 0`, play unchanged. The focus LANE shows the edit page (`live_lane_page`; `held_full.png` shows page 2's clap and hat), the others follow their playheads |
| AC-2 step entry | `test_toggle_kit`: the KIT toggles the focus instrument's bit (snare, then kick added, snare off with the kick kept, last bit off = step off); a fresh step gets vel 100, chance 100 %. `test_toggle_rico`: RICOCHET entered; MONO on RICOCHET converts (stays on); MONO on plain = off; RICOCHET on plain converts; RICOCHET on RICOCHET = off. Step ≥ length ignored, no hold. CLOUD step: note 60, vel 100. `test_queue`: 3 presses while "PENDING" all applied in order; the 33rd refused (`refused 1`), the 32nd still step 15. `test_hold`: hold + turn + release = no toggle; +1 −1 (zero net) still cancels; a second key while held is ignored; the hold ends with no toggle on a focus (OP2), page, mode or instrument change; one frame with w2 up and w5 down = toggle of 2 queued, then 5 held (releases first); a step turned off loses its lock (`nlocks 0`). Simulator: kicks entered on 2 and 10 (`step_on2/10 1`); a burst of key edges and KNOB 2 detents one frame apart **while publishes were PENDING** (`deferred_any 1`): steps 26–30 all on, chance exactly 90; ten presses in ten frames while playing: steps 16–25 on, `queued 0`, `refused 0` |
| AC-3 key LEDs | `test_leds`: stopped: kicks on 0 and 6 mid, guides 4, 8, 12 dim (the guide under a kick is mid), the snare's step not shown for the kick; cursor on a step that is on = bright; cursor on a guide = bright; snare focus shows the snare's step; length 20 page 1: keys 4–15 off, the cursor of page 0 not shown, cursor on 19 bright; black: OP1 bright, OP2–4 dim, MONO bright, RICO dim; OP5, PIT, POLY off; RICO entry type and FM focus swap them. `test_preview_property`: **1 000 random edit sequences**: `steps_preview` = what `steps_apply` writes. Simulator: `ledmid`/`leddim`/`ledbright` expectations at boot (kicks 0x1111), with the snare (0x1010 mid, 0x0101 dim), the clap's ten steps stopped (0x3FF mid, guide 28 dim); `check_app_sim.py steps` compares the four `leds` lines; the KEYS line all off |
| AC-4 per-step lock | `test_lock_reach`: 1/32 and 1/4 at 60 and 200 BPM: the lock turned far stops where DRAG + lock = **exactly ±half a step** in samples, and one tenth of ms less does not reach it (no dead travel); with DRAG +5 ms the reach is ~5 ms shorter and the sum still lands on half a step; both sides; on the KIT the focus instrument's DRAG counts (snare +15 ms); a lock turned back to 0 is removed. `test_effective`: 40 ms at 1/16 stays stored after div → 1/32; KNOB 1's value (`steps_effective_lock10`) = the clamped one the sequencer applies; the next turn starts from it. `test_lock_full_clear_chance`: 17th lock refused (`full 1`), pattern byte-identical; REC + key clears the time lock, keeps the step and a velocity lock; chance 50, 0, 100. **Audio proof** `test_audio_proof`: demo beat (JITTER 0), the engine fed by the handover (hold the snare's step 4, +15 detents, release, `steps_apply` between begin and publish): its audio equals an engine started with the locked pattern in every block, and differs from the unlocked one; on the sequencer's events every hit is unchanged except step 4's kick, snare and hat, moved by the lock (± 1 sample) to DRAG + lock; the snare on 4 at **1 324 samples** (30 ms). Simulator: `lock4 150`, `eff4 150`, then **`kit_dev1 1324`** (DRAG +15 + lock +15 ms); snare 12 back on: `lock12 -32768`, `eff12 0`; `check_app_sim.py steps` on `locked.png`: step 4's dots reach the LANE's full reach (cut at the band's last row), step 12's snare at +11 px (its DRAG), step 8's kick on the ZERO-LINE. Chance on the hat step 1: 50. A 17th lock: `full 1`, `nlocks 16`, `lock16 -32768`, KNOB 1's column reads "full" (`held_full.png`). Holding an off step: `heldon 0`, SELECT moved the TRACK's DRAG (`drag 2`), no toggle at the release |
| AC-5 red is reserved | `check_app_sim.py steps`: red (≥ 50 px: padlock and KNOB 1–2's column) in `held.png`, `held_lock.png`, `held_full.png`, none in KNOB 3–4's columns; **no red pixel** in `locked.png`, `heldoff.png` (an off step held), `rec.png` (REC held), `page2.png` and the 03-03 shots (`stage`, `playing`, `drag`, `labels`, `focus`, `stopped`). ui goldens (5 scenes) and the reference PNG (`stage.png` = `ui_render --scene demo`) unchanged: `held` 0 draws as before |
| AC-6 nothing regresses | `core/` unchanged; goldens `d065e8d6`, `8f882216`, ui goldens; `make cost` 2 967.4 / 2 980; stage, audio, controls scripts pass; sanitize, app-device pass; RAM code 17 304 B / 26 functions, `sizeof(npiq_engine)` 12 392 B. App RAM added: `steps_state` 280 B + `shown_pat` 2 528 B + a few words ≈ 2.8 KiB (docs/APP.md). New strings in `ui/strings.h` only (chance, full, kick … click: ≤ 6 letters, lowercase; test_ui checks lengths and glyphs; `ui rules ok`) |
| AC-7 Carlos plays it | **approved** at the checkpoint (2026-12-13), `make demo-steps`: play.wav, 11 shots, leds.txt. Decisions D-boot, D-inst, D-knobs, D-led, D-hold, D-lockoff and D2/D4/D13 confirmed with it |

## Negative checks (mutations, each restored after)

| Mutation | Caught by |
|---|---|
| STEPS' edits dropped when the handover is PENDING | simulator `steps.txt`: "FAIL expect step_on28 == 1, got 0", "chance26 == 90, got 98" (the PENDING burst; it survived the first run, before the burst was added — see D11) |
| a toggle ignoring the KIT mask (the whole step) | test_steps: test_toggle_kit ("kick added: mask 2") |
| the lock clamp removed | test_steps: test_lock_reach, test_effective |
| red drawn with `held` 0 | test_ui: test_stage_text (2 texts under 7:1, not in the text colour) |
| the guide LED level swapped with mid | test_steps: test_leds |
| REC + key clearing the step instead of its lock | test_steps: test_lock_full_clear_chance |
| the queue overwriting the oldest edit on the 33rd | test_steps: test_queue ("queue 32 refused 0") |
| the toggle at key-down instead of key-up | test_steps: test_hold, test_lock_reach, test_effective |
| the lock clamped on the lock alone (± half) instead of DRAG + lock | test_steps: test_lock_reach ("DRAG +5 ms: lock 625") |
| a step turned off keeping its lock | test_steps: test_hold ("its lock gone (30, 1)") |
| red while holding a step that is off | simulator `steps.txt`: "FAIL expect heldon == 0, got 1" |

## Skills

`core/` was not touched, so /dsp-implementer and /rt-safety-reviewer (required only if `core/` changes) were not
triggered; `git diff --stat core/` is empty. The render path is unchanged: `steps_apply` runs in the main loop,
between `npiq_edit_begin` and `npiq_edit_publish`, on the buffer the render does not read; the preview copy
(`npiq_pattern_copy`) is main-loop only.

## Deviations from the plan

| ID | Deviation | Why |
|---|---|---|
| D1 | The lock's reach is computed in samples, as the smallest lock (tenths of ms) that `npiq_seq_ms10_to_samples` turns into the remaining half step (`ms10_reaching`), not by `live_ms10` of the half step | `live_ms10` rounding left the sum 2 samples short of half a step (found by test_lock_reach); now DRAG + lock lands exactly on it |
| D2 | "The held step is on" is the focus instrument's bit on the KIT (what its key LED shows), not `step.on` | a lock is per step and moves every instrument on it, but the hold and the red state follow what the key shows; to lock a hat-only step, pick the hat |
| D3 | A lock turned back to 0 is removed | a 0 lock changes nothing and would hold one of the 16 |
| D4 | A fresh step (off → on) starts clean: vel 100, chance 100 %, no condition, no flags (TRACKS 1–3: note 60). Adding an instrument to a step already on keeps its RICOCHET flag in MONO (sets it in RICOCHET) | the flag is per step, shared by its instruments; MONO adding a snare must not silently stop a bouncing kick |
| D5 | The key tables are checked equal to plat.h's at run time (`expect keymap 1` in steps.txt), not at compile time | C99 cannot compare two initialiser lists at compile time; steps.c must not include plat.h |
| D6 | Extra host words: `heldon`, `full`, `deferred_any`, `ricoN`, `effN`, `ledbright/ledmid/leddim`, `keymap` | the checks above need them |
| D7 | The simulator's lock check is `kit_dev1 1324`, the AC's 1 323 ± 1 | DRAG and lock are converted to samples separately (662 + 662) |
| D8 | The locked dot check: the 30 ms dot is at LENS 25's full reach (18 px, cut at the band's last row), not `ui_lens_px(150, 250)` | the dot shows DRAG + lock (30 ms), past ±25 ms; the exact DEVIATION is proved by `kit_dev1` and test_audio_proof |
| D9 | When a hold starts, a value still shown in the knob row is cleared (labels) | the previous value ("+2 snare") was drawn red under the held state (seen in the first shots) |
| D10 | PRESETS / ALGORITHM turned while a step is held keep their meaning and cancel the toggle | "any encoder turned" (AC-2) |
| D11 | `steps.txt` gained a burst section (edges and detents a frame apart) and the app a `deferred` counter | the first mutation run showed the PENDING path was never exercised by the 10-press test; the burst makes it happen (`deferred_any 1`) |
| D12 | New file `app/npiq/tests/steps_demo.txt` (the demo session) and Makefile target `demo-steps` writing `build/app/steps/` | AC-7 |
| D13 | Dim key level: `plat_lights(..., glow 1)` replaces `plat_leds` (glow 2) | plan: three levels, guides at glow; the buttons' unlit glow is one step dimmer than in 03-03 (device check in 03-06 [M0]) |

## Decisions confirmed at the checkpoint (Carlos, 2026-12-13)

D-boot (boots in STEPS), D-inst (SEL + ALGORITHM picks the KIT instrument), D-knobs (KNOB 1 lock, KNOB 2 chance,
no velocity), D-led (bright cursor / mid step on / dim guides), D-hold (toggle at release), D-lockoff (a step off
loses its lock), and D2/D4 above.
