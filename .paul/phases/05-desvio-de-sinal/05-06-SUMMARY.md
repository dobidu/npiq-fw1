---
phase: 05-desvio-de-sinal
plan: 06
subsystem: ui/wear, app strobe guard
tags: [wear, clean-screen, strobe, ac-15, ac-19, ui, c99]
requires:
  - phase: 05-desvio-de-sinal
    provides: master WEAR macro on ALGORITHM and the SIGNAL screen (05-05), WEAR chain (05-02)
provides:
  - wear pass over the data of bands 1-4 (trail + ghost from 33, ripple + palette rotation from 66, checker knock-out from 83), measure pixels protected by a colour whitelist and recorded text boxes
  - CLEAN SCREEN flag (host command "clean 0|1"), bit for bit the WEAR 0 screen
  - strobe meter (per-band mean luminance, runs of >= 2 bands, 1 s window in ms) and guard (animated bands held, edits first, forced draw after 1 s counted)
  - AC-15 sweep (ui_render --sweep) over all 30 UI scenes; six wear scenes appended
affects: [05-07 close, phase 7 SETUP item for CLEAN SCREEN, M0 UI cost and AC-21 capture]
key-files:
  created: [ui/wear.c, ui/wear.h, app/npiq/strobe.c, app/npiq/strobe.h, tests/test_wear_ui.c, tests/test_strobe.c,
            app/npiq/tests/wear_ui.txt, app/npiq/tests/wear_ui_demo.txt, tests/golden/ui/*-wear*.png, tests/golden/ui/stage-clean.png]
  modified: [ui/palette.h, ui/target.h, ui/font.c, ui/draw.c, ui/stage.c, ui/stage.h, app/npiq/app.c, app/npiq/app.h,
             app/npiq/units/ui_unit.c, host/ui_render.c, tests/check_stage_png.py, tests/check_app_sim.py, Makefile,
             tests/golden/ui/ui.sha256, tests/golden/README.md, docs/UI.md, docs/APP.md, docs/CONTROLS.md, CHANGELOG.md]
key-decisions:
  - "Checkpoint approved without changes (Carlos 2026-12-23): stage strengths, ghost partners KIT <-> FM and CLOUD <-> TAPE"
  - "Track-coloured marks (step cursor, FM algorithm outline, envelopes, DRIFT bars) wear as data; no protect rect"
  - "flash_max 0 on every app screen accepted; the meter is proven by test_strobe"
  - "UI cost (about 432 cycles/frame sustained, about 1 619 worst frame, x2 estimate) goes to M0 with the render x2 line"
  - "AC-18 dot shapes at WEAR >= 66 change by design; CLEAN SCREEN is the way out"
patterns-established:
  - "Measure vs data by colour whitelist: any colour outside the 8 data colours is measure and never written"
  - "Text renderers record their opaque box in the band (wrect); a later pass treats it as protected"
  - "Animated redraws go through a guard; edits and screen changes are never held and take the frame slots first"
duration: one session
started: 2026-12-22T15:00:00-03:00
completed: 2026-12-23T10:30:00-03:00
description: "The screen wears with the sound: a wear pass over bands 1-4 driven by the master WEAR macro, measure untouched across 30 scenes (AC-15), CLEAN SCREEN, strobe meter and guard (AC-19); no sound change"
type: Summary
about: "npiq FW-1"
---

# Phase 5 Plan 06: Wear Visual + CLEAN SCREEN Summary

**The STAGE, TIME, PITCH and SIGNAL screens now wear with the master WEAR macro. From 33 the data gets a trail and a
ghost in the partner TRACK colour; from 66 the rows ripple and the colours rotate every 250 ms; from 83 a checker
knock-out. GRID, ZERO-LINE, text and red never change: this is checked on all 30 UI scenes at every stage and tick.
CLEAN SCREEN gives back the WEAR 0 screen bit for bit. A strobe meter and guard keep animated redraws under 3
changes a second for any run of bands. Nothing in `core/` changed, and every audio golden is the same.**

## Performance

| Metric | Value |
|--------|-------|
| Duration | one session (plan and audit on 2026-12-22; Tasks 1–3 on 2026-12-23 00:03 → 00:16 commits; checkpoint approved 2026-12-23) |
| Tasks | 4 of 4 (3 auto, 1 checkpoint) |
| Commits | b5d6b24, 62048b0, d14f6ef (+ e01b83c APPLY state) |
| Files | 35 changed, +1 793 / −17 |

## Acceptance Criteria Results

| Criterion | Status | Notes |
|-----------|--------|-------|
| AC-1: The wear pass changes only data, by the WEAR macro | Pass | The stages are as specified. The data set is a whitelist of 8 colours. Trail and ghost shades are disjoint from the data set (unit test). Integers only, two 240 B rows on the stack, no heap. The box limit is 20, not 16 (deviation 2) |
| AC-2: Measure never melts (AC-15) | Pass | Sweep: 30 scenes × WEAR 33/50/66/83/100 × tick 0..15. The measure is identical, there is no new red, and the writable colours are outside the red band. The 24 old hashes are unchanged. stage-wear100 has 67.9 % of its data changed (the gate is ≥ 15 %). AC-14 and AC-18 are checked on the scenes, but dot shapes at ≥ 66 are not asserted (deviation 6, accepted) |
| AC-3: CLEAN SCREEN | Pass | The stage-clean hash equals basic. `clean 0\|1` and `expect clean` work. With it on, the tick advances 0 times a second and nothing is marked dirty |
| AC-4: The app drives the wear and never strobes (AC-19) | Pass | Stage and value changes mark bands 1–4 dirty. The tick advances 4 times a second only at WEAR ≥ 66 with clean off. `bands_max` 2. Over the run, `flash_max` 0 on every screen and WEAR, `strobe_held` 0, `strobe_forced` 0. A knob edit at WEAR 100 lands in the next frame. The time base is in ms. `test_strobe` has 18 checks covering 2/4/8 Hz, guard 2/3/3, regions and hysteresis |
| AC-5: Scenes, checks, nothing regresses | Pass | 6 scenes appended. The 13 audio goldens are unchanged. `test` (gcc and clang), `sanitize`, `target`, `cost`, `ui-rules`, `app-test`, `demo-app` and `app-device` (built, NOT installed) give rc=0. Engine 24 456 and `.app_ram` 44 928 are unchanged; `.data+.bss` grows by 608 B. The cost is measured on the host and estimated on the target. emu-smoke passes (a hint) |

## Accomplishments

- **`ui/wear.c`.** A per-row classify step marks each pixel as data, writable black or protected, and skips rows with
  no data. Next a layer step applies the ripple and rotation. Last, a right-to-left write puts data or the knock-out,
  else the ghost, else the trail. Host time is 6–17 µs a band; an earlier version took about 29 µs and gave the same
  pixels.
- **`ui/font.c`.** `ui_text` records its opaque box in the band, clipped. Past `UI_WEAR_RECTS` it sets `wover`, and
  that band is not passed (counted in `wear_skipped`).
- **`app/npiq/strobe.c`.** A pure meter: `strobe_note` and `strobe_frame`, with regions over every run of ≥ 2
  bands, anchor hysteresis and a 1 000 ms window.
- **`app.c`.**
  - Edits are drawn before animated bands. Animated bands go through `strobe_go`, which holds a band for at most
    1 s, then forces the draw and counts it.
  - `wear_edit` and `wear_anim` run the wear updates.
  - New expect keys, and the `clean` host command.
- **Tests:**
  - `test_wear_ui` (817 checks) and `test_strobe` (18);
  - the sweep in `make test`;
  - `check_stage_png` wear rules;
  - `check_app_sim wear_ui`.

## Task Commits

| Task | Commit | Type | Description |
|------|--------|------|-------------|
| Task 1: wear pass in ui/ and AC-15 | `b5d6b24` | feat | wear pass, palette helpers, text-box record, scenes, sweep, test_wear_ui |
| Task 2: app wiring, CLEAN SCREEN, strobe | `62048b0` | feat | strobe meter and guard, wear_edit / wear_anim, clean command, wear_ui scripts |
| Task 3: optimization, cost, docs, evidence | `d14f6ef` | perf/docs | row skip and single reverse pass (same pixels), cost, sizes, docs, EVIDENCE |
| Task 4: checkpoint (Carlos) | — | — | approved without changes, 2026-12-23 |

## Decisions Made

| Decision | Rationale | Impact |
|----------|-----------|--------|
| Stage strengths and ghost partners as built | Checkpoint images approved | — |
| Track-coloured marks wear (no protect rect) | Decided by colour; they are the TRACK's data | The cursor in TIME wears across the band |
| `flash_max` 0 in the app accepted | Bands sit at 0–8.3 % luminance; the 10 % step is out of reach | The meter is proven by unit tests; revisit with the AC-21 capture at M0 |
| UI cost goes to M0 | About 432 sustained and 1 619 worst frame, against 196.8 left beside the render ×2 | CLEAN SCREEN removes the pass; M0 decides with the render line |
| AC-18 shapes at ≥ 66 not asserted | Knock-out and ripple change them by design | CLEAN SCREEN is the accessible way out (phase 7 SETUP) |

## Deviations from Plan

### Summary

| Type | Count | Impact |
|------|-------|--------|
| Auto-fixed | 9 | Measurement and structure; every AC holds |
| Scope additions | 0 | Extra probes and `--bench` only |
| Deferred | 2 | UI cost and the strobe proxy, both for M0 |

**Total impact:** behaviour as specified; one limit raised by measurement (`UI_WEAR_RECTS` 20).

### Auto-fixed Issues

1. **Sweep location.** The AC-15 sweep runs in `host/ui_render --sweep`, where the scene builders live, not in
   `test_wear_ui`.
2. **`UI_WEAR_RECTS` is 20, not 16.** SIGNAL page 2 records 14 boxes in one band, and the audit asks for ≥ 4 spare.
   The sweep fails a scene that leaves fewer.
3. **Strobe API.** It is `strobe_note` plus `strobe_frame`, so two bands drawn in one frame count as one change.
   `strobe_count` was added for the tests.
4. **Pass structure.** The layer is built once, then written in one reverse pass. The step order is the plan's.
5. **Task 3 optimization.** Rows with no data are skipped, black is tested first, and the trail is found in the
   reverse pass. The pixels are identical.
6. **AC-18 on the wear scenes.** Position, labels, text boxes and no-red are checked. Dot shapes at ≥ 66 are not
   asserted (accepted at the checkpoint).
7. **Extra probes and tools.** The probes `wear_snap` / `wear_since`, `flash_reset`, `lum0..5` and `dirty0`, and
   `ui_render --bench N`.
8. **PITCH in `wear_ui.txt` uses focus FM.** The KIT has no pitch, so its PITCH screen is empty.
9. **`flash_max` 0 everywhere.** This is reported, not hidden.

### Deferred Items

- **UI cost of the wear pass.** About 432 cycles/frame sustained and about 1 619 in the worst frame (static
  estimate ×2), against 196.8 left beside the render ×2. M0 decides (STATE Deferred).
- **Strobe meter is a mean-luminance proxy.** Revisit with the device capture (AC-21) at M0 (STATE Deferred).
- **From the audit.** The `wear_tick` wrap needs no action, and the target cycle numbers come at M0.

## Issues Encountered

| Issue | Resolution |
|-------|------------|
| `test_wear_ui` first run: 3 failures | All 3 were wrong expectations: the ZERO-LINE pixel under the block, the rotated ghost colour, and data never on GRID. The tests were fixed |
| `memset` reference in `wear.o` (the rect fill loop) | The fill goes through a volatile pointer; `check_core_symbols` is clean |
| `check_stage_png` AC-14 contrast 1.80 on pitch-wear100 | This is GRID text that predates 05-06. Text boxes are now compared with the base scene |
| `test_strobe` off by one from 33 ms frame quantisation; region case wrong | Frames are 25 ms. Band 0 is held via run 0–3 |
| `clock_gettime` unavailable under `-std=c99` | `clock()` is used |
| `check_app_sim` dimmed a tuple | Fixed |
| The UI.md box count was written before measuring | It was measured, and corrected to 14 |

## Verification

These all gave rc=0, with detail in 05-06-EVIDENCE.md:
- `make test` (gcc and clang), `sanitize`, `target`, `cost` (render ×2 still 7 963.2), `ui-rules`, `app-test` and
  `demo-app`;
- `app-device` (built, NOT installed).

`unshare -rn make emu-smoke`: pass (a hint). `git diff c4c33ef -- core/` is empty.

Skill audit: no skills were required. The optional /dataviz and /impeccable were not loaded; the AC-18 rules come
from the plan.

## Next Phase Readiness

**Ready:**
- The wear visual and CLEAN SCREEN for phase 7: the SETUP item, plus a LAYER legend if one is wanted.
- 05-07, the phase 5 close:
  - aliasing audit;
  - 5 ms peak hold on the limiter;
  - WEAR saturation aliasing at high drive;
  - ADAA1 in the echo loop;
  - D2 (min/max decimation of the residual);
  - the phase transition.

**Concerns:**
- **CPU.** The UI cost adds to an already over-budget render ×2 (177 %); M0 decides.
- **RAM.** `.app_ram` has 128 B left and the engine 120 B left. The UI took 608 B of `.bss` and about 1 KiB of
  extra stack on the deepest draw chain; `stack_check` is still deferred.

**Blockers:**
- None for 05-07 (host).

---
*Phase: 05-desvio-de-sinal, Plan: 06*
*Completed: 2026-12-23*
