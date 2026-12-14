---
phase: 03-relogio-sequenciador-e-kit
plan: 07
subsystem: core (seq: the shared RICOCHET gap rule; engine: rico_k), ui (TIME page 2 figure), app (ENV pages, page-2 knobs, marker)
tags: [c99, time-screen, ricochet, figure, kit, fm1-base-simulator]

requires:
  - phase: 03-06
    provides: TIME page 1 (live_time, band_* fields), per-voice pending deltas, irico / trico, inst_hits
provides:
  - npiq_rico_gaps / npiq_rico_keep16: the one copy of the RICOCHET gap and decay rule, used by the sequencer and the UI
  - rico_k[11]: each voice's last sound (0 hit, k bounce k), NONE at init and at each start
  - TIME page 2: the focus voice's ball over a ruler in ms (bands 1-2), page 1's focus LANE (band 3), velocity bars (band 4)
  - ENV in TIME turns the page 1 <-> 2; KNOB 1-4 on page 2 edit grav, bounce, count, decay per voice
  - the marker: the bounce that last sounded, filled, one read a frame
affects: [03-08 M0 device (marker latency and frame rate on the panel), phase 4 PITCH (rise editing), phase 7 (dir editing)]

tech-stack:
  added: []
  patterns:
    - "a rule the screen draws comes from the same function the render uses (npiq_rico_gaps), never a re-derivation"
    - "host-only fixtures through app_expect side effects (rico_fixture, render_hold, gaparm), absent on the device"
    - "a measurement exact to the sample by one-sample render calls, valid because the output is split-independent"

key-files:
  created: [app/npiq/tests/time2.txt, app/npiq/tests/time2_demo.txt, tests/golden/ui/time2-kit.png, tests/golden/ui/time2-fm.png, .paul/phases/03-relogio-sequenciador-e-kit/03-07-EVIDENCE.md, .paul/phases/03-relogio-sequenciador-e-kit/03-07-AUDIT.md]
  modified: [core/seq/seq.c, core/seq/seq.h, core/engine.c, core/engine.h, ui/stage.c, ui/stage.h, ui/strings.h, app/npiq/app.c, app/npiq/live.c, app/npiq/live.h, host/ui_render.c, tests/test_seq.c, tests/test_engine.c, tests/test_live.c, tests/check_stage_png.py, tests/check_app_sim.py, tests/golden/ui/ui.sha256, tests/golden/README.md, app/npiq/tests/time.txt, Makefile, docs/SEQ.md, docs/CORE.md, docs/BUDGETS.md, docs/UI.md, docs/APP.md, docs/CONTROLS.md, CHANGELOG.md]

key-decisions:
  - "Carlos (plan): figure in bands 1-2, LANE in 3, velocity in 4; ENV toggles pages; rise and dir drawn only; marker per bounce"
  - "Carlos (checkpoint): D-grav (no unit), D-fixture, D-hold, D-measure, two-line rise"
  - "The inline helpers take values and keep_16 is not clamped twice: that keeps 03-06's loop layout, so SEQ_LOOP_TRIPS stays valid"

patterns-established:
  - "mutation harness: judge by exit code and the first real FAIL line, touch restored files; a mutation the compiler kills is rewritten"
  - "a burst across a focus change is tested with the render held, not by timing luck"

duration: one session
started: 2026-12-13T21:04:02-03:00
completed: 2026-12-13T22:07:30-03:00
description: "TIME page 2: the RICOCHET ball drawn from the sequencer's own gap rule, edited with grav/bounce/count/decay, the bounce that sounded marked"
type: Summary
about: "npiq FW-1"
---

# Phase 3 Plan 07: TIME page 2, the RICOCHET figure — Summary

**ENV on TIME now opens page 2: the focus voice's RICOCHET ball as it plays, from the sequencer's own gap rule, with
KNOB 1-4 for grav, bounce, count and decay and a filled ball on the bounce that last sounded. Checked on the host
and in the simulator; nothing installed (M0 held).**

## Performance

| Metric | Value |
|--------|-------|
| Duration | one session (plan, audit, apply, checkpoint) |
| Tasks | 3 auto + 1 checkpoint, all done |
| Commits | 0bbfaef (Task 1), 1778a08 (Task 2), 62c9fb6 (Task 3) |

## Acceptance Criteria Results

| Criterion | Status | Notes |
|-----------|--------|-------|
| AC-1: the figure is the ball, plus rico_k | Pass | test_rico_gaps: 2 000 random settings exact against the sequencer, an exhaustive oracle (304 000) from docs/SEQ.md; test_rico_k |
| AC-2: the figure (bands 1-2) | Pass | test_rico_figure against float physics (landings, arcs, ticks within 1 px; 84 215 checks), the extremes (22 277 ms, T 5 s; one 20 ms gap), overlapping landings not spread; no red (check_stage_png) |
| AC-3: band 3 and the bars | Pass | band 3 equal to page 1's focus band pixel for pixel; bars = the keep16 iteration |
| AC-4: navigation | Pass | time2.txt; page 1 and the STAGE pixel-equal after the round trips; time.txt unchanged in its expectations |
| AC-5: the page-2 knobs edit what plays | Pass | ranges, per-voice deltas across a held-render burst, held step, 4 hits a loop at count 3; first bounce gap 4412 samples = figure (gap_err 0); in the audio 90.92 ms vs 90.9 ms |
| AC-6: the marker | Pass | > 0 playing, −1 stopped; page 1 redraws nothing (marksince 0); FM's own voice |
| AC-7: nothing regresses | Pass | goldens d065e8d6 / 8f882216, 7 old UI PNGs byte-identical, all earlier scripts; cost 226.0 / 240 and 3 060.5 / 3 063; app-device built, not installed; 24 mutations caught |
| AC-8: Carlos looks and listens | Pass | approved 2026-12-13 (make demo-rico) |

## Accomplishments

- One gap rule for sound and screen: `npiq_rico_gaps` / `npiq_rico_keep16` are the code `ball_hit` runs, with goldens
  unchanged and the merge's loop layout (and its cost map) kept.
- The figure is honest physics: time horizontal, arc height ∝ gap², overlaps left where they fall, a ruler from
  10 ms to 5 s; the extremes are tested.
- The app edits the ball per voice and shows the bounce that sounded, with the first bounce proven where the figure
  says, to the sample and by ear.

## Files Created/Modified

| File | Change | Purpose |
|------|--------|---------|
| core/seq/seq.c, seq.h | Modified | inline gap / order / keep16 helpers shared by ball_hit and the exported API |
| core/engine.c, engine.h | Modified | `rico_k[NPIQ_VOICES + 1]` (sink byte from the RT review) |
| ui/stage.c, stage.h, strings.h | Modified | `ui_rico`, `page`, fig_band, bars_band; grav, bounce, count, decay, inv, s |
| app/npiq/live.c, live.h | Modified | `live_rico`; `live_time` sets page 1 |
| app/npiq/app.c | Modified | ENV pages, rico_knob, rico_take, marker, host fixtures and keys |
| host/ui_render.c, tests/golden/ui/* | Modified/Created | scenes time2-kit, time2-fm (9 in the golden) |
| tests/test_seq.c, test_engine.c, test_live.c | Modified | test_rico_gaps, test_rico_k, test_rico_figure |
| tests/check_stage_png.py, check_app_sim.py | Modified | TIME2 rules; time2 (shots, marker, onsets in t2_click.wav) |
| app/npiq/tests/time2.txt, time2_demo.txt | Created | the script; `make demo-rico` |
| Makefile, docs/*, CHANGELOG.md | Modified | demo-rico, app-test time2, -lm for test_live; UI, APP, CONTROLS, SEQ, CORE, BUDGETS |

## Decisions Made

| Decision | Rationale | Impact |
|----------|-----------|--------|
| Helpers by value, keep16 clamped once | other forms moved ball_hit out of the @12 region (model 256–260, an overcount) | SEQ 226.0 of 240 with the same 12 loops; sensitivity noted in BUDGETS.md |
| Ticks counted from the ball's exact length in samples | the rounded ms picked the wrong T at a boundary | ruler correct at every length |
| Host fixtures rico_fixture / render_hold / gaparm | no control for dir / rise yet; PENDING window too short to test by timing; exact measure | approved by Carlos (D-fixture, D-hold, D-measure) |
| Page 2 playhead redraws band 3 only | bands 1, 2, 4 do not depend on it | leaves frame budget for the marker |

## Deviations from Plan

| Type | Count | Impact |
|------|-------|--------|
| Auto-fixed | 5 | test/harness correctness; no scope change |
| Scope additions | 4 | host-only keys and fixtures for testability |
| Deferred | 0 | — |

- Rise drawn on two lines (`+120` / `ct`): 43 px column (approved).
- D-fixture, D-hold, D-measure: host-only (approved).
- Added keys `fig_gap1s`, `gap_err`, `marksnap` / `marksince`.
- String id `BCOUNT` for "count" (`UI_S_COUNT` is the enum's size).
- Auto-fixes: the float oracle uses the quantised restitution; ticks from samples; a comment quote tripped the
  ui-rules literal scan; stale objects after mutation restore (harness now touches); mutations killed by the
  compiler rewritten.

## Issues Encountered

| Issue | Resolution |
|-------|------------|
| Refactor first modelled SEQ 256–260 of 240 | layout overcount; source form changed until 03-06's layout returned (226.0) |
| Mutation C4 (rest rule) survived the sequencer-vs-figure test | both share the rule; independent documented-rule oracle added |
| A1 survived the burst (timing luck), A6 survived (no FM marker check) | render_hold; FM RICOCHET step playing with marksince |
| hitsince window edge on a bounce | window moved to a quiet point of the loop |

## Next Phase Readiness

**Ready:**
- Phase 3 host work complete: clock, sequencer, KIT, STAGE, STEPS, KEYS, TIME pages 1–2.

**Concerns:**
- Marker and figure redraw rate on the real panel (frame time, two bands a frame): measure in 03-08 [M0].
- CPU margin still thin (render 3 060.5 of 3 063): calibration at M0 decides.

**Blockers:**
- 03-08 and 02-05 are [M0]: wait for Carlos to open the M0.

---
*Phase: 03-relogio-sequenciador-e-kit, Plan: 07*
*Completed: 2026-12-13*
