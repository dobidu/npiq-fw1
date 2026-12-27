---
phase: 07-persistencia-midi-e-acabamento
plan: 05
subsystem: ui (overlay), app/npiq (layers.[ch], LAYER/HOME handling, lights, breath), tests
tags: [legend, help, overlay, layer, leds, breath, dim, self-check, mutation, c99]
requires:
  - phase: 07-persistencia-midi-e-acabamento
    provides: 07-01 SCENES (SEL STEPS op5/op6), 07-02 SAVE LAYER (load, copy, undo), 07-04 the SRAM freed
  - phase: 05-signal
    provides: 05-06 wear pass and strobe guard (the overlay's gate sits before them)
provides:
  - ui overlay (ovl / hi / blk, ui_block, ovl_band): bands 1-4 as a 4x4 grid of blocks, one gate in ui_stage_band, never worn or red
  - app/npiq/layers.[ch]: one const table per LAYER state (8), the help tables (5 screens x 2 pages), layers_keys / layers_find / layers_hi / layers_help, the breath table
  - LAYER legend at 300 ms (first LAYER down holds, sub-state followed, a turn ends it), HOME tap at release / help held, the masks
  - REC and SEL key lights = the table's keys
  - dim layer breathing (800-3 200 ns, 4 s, plat_dim_ns only on change), SAVE pending 1 Hz
  - host: ledlog, lsnap self-check, dim_calls, legend_* expects
affects: [07-06 (SETUP on GLO uses the same block renderer; GLO is not a LAYER today), 07-07 (RT of the new paths, mutants), M0 (breath and legend legibility on the device)]
key-files:
  created: [app/npiq/layers.c, app/npiq/layers.h, app/npiq/tests/legend.txt, app/npiq/tests/help.txt, app/npiq/tests/leds.txt,
            tests/gen_layers_check.py, tests/check_leds.py, tests/mutate_layers.py,
            tests/golden/ui/legend-*.png (8), tests/golden/ui/help-*.png (10)]
  modified: [ui/stage.c, ui/stage.h, ui/palette.h, ui/strings.h, app/npiq/app.c, app/npiq/app.h, app/npiq/units/ui_unit.c,
             host/ui_render.c, tests/test_ui.c, tests/check_app_sim.py, tests/golden/ui/ui.sha256, tests/golden/README.md, Makefile,
             docs/APP.md, docs/CONTROLS.md, docs/UI.md, docs/BUDGETS.md, CHANGELOG.md]
key-decisions:
  - "The table in layers.c is the one source of the legend and the REC/SEL lights; a self-check proves it against the behaviour"
  - "A knob or encoder turn ends the legend for the hold (SEL is the knobs' modifier)"
  - "HOME tap acts at release; anything pressed under help is ignored until let go"
patterns-established:
  - "Overlay gate first in ui_stage_band: every redraw source draws it, release marks bands 1-4 dirty and redraws from the model"
  - "lay_btn stores button + 1 (0 = none) so zeroed .bss never names a button"
  - "Host LED log on stdout (led lines) + an offline checker with built-in negative cases"
duration: ~1 session
completed: 2026-12-27
description: "LAYER legends and HOME help as a block overlay over bands 1-4, REC/SEL lights from one table, breathing dim layer, SAVE pending at 1 Hz"
type: Summary
about: "npiq FW-1"
---

# Phase 7 Plan 05: LAYER legends, HOME help, breathing lights Summary

**Holding any LAYER button or HOME for 300 ms now explains the panel in bands 1-4, from the same const table that
drives the REC/SEL key lights; the dim LEDs breathe and SAVE pending blinks at 1 Hz.**

## Performance

| Metric | Value |
|--------|-------|
| Completed | 2026-12-27 |
| Tasks | 3 of 3 + checkpoint approved (Carlos, "aprovado") |
| Commits | dbaafdf, 71fa76c, 8eefe90, b4ed38e, 8d33aa2 |

## Acceptance Criteria Results

| Criterion | Status | Notes |
|-----------|--------|-------|
| AC-1: legend at 300 ms, gone at release | Pass | 250 ms no / 330 ms yes; every screen and page; `bands_moved 0` after release; fresh redraw after a changed state; taps unchanged; one LAYER at a time |
| AC-2: only the keys that act, lights the same | Pass | self-check 8 states x 27 keys, 697 checks, named predicate per action; `legend_lit` exact; `preset` left out of SEL (deviation) |
| AC-3: measurement, not data | Pass | no red, WEAR 100 = CLEAN, greys apart, text ≤ 58 px; ui-rules; 18 new goldens, 41 old identical |
| AC-4: HOME held is help | Pass | every screen and page; tap turns the page at release; HOME under a LAYER ignored; keys/buttons ignored under help, knobs work |
| AC-5: three states, slow breath | Pass | 800..3 200 ns, lows 4 000 ms apart, step ≤ 118 ns; SAVE 496..512 ms; no 3 changes in 900 ms without input/beat; 2 negative checks fail as they must; ≤ 64 plat_dim_ns calls per 4 s |
| AC-6: nothing else moves | Pass | make test (gcc, clang), sanitize, cost, app-device, emu-smoke (hint); core/ and platform/ no diff; .app_ram 46 064; SRAM free 12 432 (−32 B ≤ 64); mutants 38/38 |

## Accomplishments

- One overlay gate in `ui_stage_band`: every redraw source (edit, playhead, residual, TAPE, wear tick, strobe guard) draws the legend, and the release redraws from the current model.
- `layers.c`: 8 LAYER tables + 10 help tables, all const in flash, checked against the real behaviour key by key.
- Lights: three states plus a dim layer that breathes, with a checker that proves the 1 Hz rule and fails on known-bad blinks.

## Deviations from Plan

| # | Deviation | Why | Impact |
|---|-----------|-----|--------|
| 1 | A knob/encoder turn ends the legend until release | `sound.txt`: SEL + knob edits rows the legend covered | Approved at the checkpoint |
| 2 | SEL band 4 omits `preset` | SEL + PRESETS does nothing yet (AC-2 forbids listing it) | Revisit if PRESETS gains a SEL meaning |
| 3 | 4 extra help goldens (page 2 of TIME, PITCH, SOUND, SIGNAL) | every page has help | +4 goldens |
| 4 | HOME tap acts at release | a hold must not turn the page | ~100 ms later tap |
| 5 | Ignore rules: HOME under a LAYER; anything pressed under help until let go | AC-4 edges | none |
| 6 | `check_app_sim.py` leds lines drop the dim pulse | the pulse is time-dependent now | check_leds covers it |
| 7 | LED log on stdout, not a file | fm1-base gives the app no output dir; fm1-base pinned | none |
| 8 | Mutant "overlay worn" replaced by "over the status band" | equivalent: wear pass touches data colours only | documented in the script |

Auto-fixed during APPLY: `lay_btn` zero = B_FX (stored as button + 1); relocated pointer table in help (ternary);
the per-ms input() flag kept sticky to the frame's log line; legend show/hide frames exempt in the LED log.

## Skill audit

No required skill applies (core/, platform/ and the audio path untouched; PLAN "Required Skills"). /impeccable
(optional) not needed: no redesign asked at the checkpoint.

## Deferred

- RT-03 (KEYS key-ups dropped with the queue full) and the RT of the new paths → 07-07 (decision 6).
- Breath and legend legibility on the real panel and screen → [M0].
- SEL + PRESETS meaning (then `preset` joins SEL's legend) → open.

## Next Phase Readiness

**Ready:** block renderer and help tables reusable for 07-06's SETUP page; SRAM free 12 432 (spare 8 192).
**Concerns:** `.app_ram` 46 064 of 46 080 (16 B): new RAM code in 07-06 needs a line move.
**Blockers:** none.

---
*Phase: 07-persistencia-midi-e-acabamento, Plan: 05*
*Completed: 2026-12-27*
