---
phase: 03-relogio-sequenciador-e-kit
plan: 06
subsystem: core (seq: per-instrument JITTER and chance; engine: inst_hits), ui (TIME view), app (ENV / HOME, TIME knobs)
tags: [c99, time-screen, jitter, chance, ricochet, kit, fm1-base-simulator]

requires:
  - phase: 03-05
    provides: the handover with pending deltas, STEPS' page and held step, KEYS live notes, the STAGE's LANE drawing
provides:
  - per-instrument JITTER (TRACK + instrument, held at 100) and chance (stored as drop = 100 - chance) in core/, and a chance per FM / CLOUD / TAPE TRACK, own salt, rolled after the step's chance and condition; a skipped hit throws and cuts no RICOCHET ball; live notes skip it
  - inst_hits[8] in npiq_engine
  - the TIME screen page 1 (ENV): KIT as kick / snare / hats / rest bands, other TRACKS as four 16-step pages
  - KNOB 1-4 on TIME: DRAG, JITTER, chance, RICOCHET count of the KIT's focus instrument or of the TRACK
  - the STAGE draws the same JITTER / chance rule
affects: [03-07 TIME page 2 (RICOCHET figure), 03-08 M0 device, phase 4 voices (TRACK chance already rolled)]

tech-stack:
  added: []
  patterns:
    - "zero-initialised fields mean the neutral value (drop, not chance): a pattern zeroed without its init plays everything"
    - "one fill_page drawing shared by the STAGE and TIME, so both screens show the same rule"
    - "pending knob deltas keyed by the object they were turned for (instrument, TRACK), not the focus at handover"

key-files:
  created: [app/npiq/tests/time.txt, app/npiq/tests/time_demo.txt, tests/golden/ui/time-kit.png, tests/golden/ui/time-fm.png, .paul/phases/03-relogio-sequenciador-e-kit/03-06-EVIDENCE.md, .paul/phases/03-relogio-sequenciador-e-kit/03-06-AUDIT.md]
  modified: [core/seq/pattern.h, core/seq/seq.c, core/engine.c, core/engine.h, core/budget.h, ui/stage.c, ui/stage.h, ui/strings.h, app/npiq/app.c, app/npiq/live.c, app/npiq/live.h, host/ui_render.c, tests/test_core.c, tests/test_seq.c, tests/test_engine.c, tests/test_live.c, tests/test_ui.c, tests/check_stage_png.py, tests/check_app_sim.py, tests/golden/ui/ui.sha256, tests/golden/README.md, Makefile, docs/BUDGETS.md, docs/SEQ.md, docs/CORE.md, docs/UI.md, docs/APP.md, docs/CONTROLS.md, CHANGELOG.md]

key-decisions:
  - "Budget (Carlos): sequencer line 220 -> 240 from the reserve (427 -> 407, 8.3 %; test floor 8.3 %), after the merge's bounce write was found bounded too low (@12, runs up to 33)"
  - "D-groups, D-pages, D-rico4, D-chance confirmed at the checkpoint (Carlos)"
  - "D1: chance stored as drop = 100 - chance; D2: no dimmed label past the length (HANDOFF 5.5.2: text never dims), the empty band is the cue"

duration: ~1 session
started: 2026-12-13
completed: 2026-12-13
description: "TIME screen page 1: the KIT in four instrument bands and the other TRACKS in four pages, with per-instrument DRAG, JITTER, chance and RICOCHET count on the knobs; JITTER and chance per instrument in core/, goldens bit-identical"
type: Summary
about: "npiq FW-1"
---

# Phase 3 Plan 06: TIME screen, page 1 Summary

**ENV opens TIME: the KIT as kick / snare / hats / rest, FM / CLOUD / TAPE as four 16-step pages; KNOB 1–4 shape the focus instrument's DRAG, JITTER, chance and RICOCHET count, which `core/` now plays per instrument. At the defaults the sound and the STAGE are bit-identical to 03-05.**

## Performance

| Metric | Value |
|--------|-------|
| Duration | one session (2026-12-13) |
| Tasks | 3 auto + 1 checkpoint (approved) |
| Files | 6 created, 31 modified |
| Commits | 4c02f2f (Task 1), 7bc8a8e, 78b78a9 (Task 2), 4d7c953 (Task 3), 17fa0f5 (state) |

## Acceptance Criteria Results

| Criterion | Status | Notes |
|-----------|--------|-------|
| AC-1: per-instrument JITTER and chance, defaults bit-identical | Pass | goldens d065e8d6 / 8f882216 every block size; rates within 2 points over 10 000 loops; kick × clap product 56–64 %, joint independence; skipped throw cuts no ball (200 loops); live notes skip chance; `inst_hits[8]`; cost within after Carlos's budget move |
| AC-2: KIT bands | Pass | `time-kit` reference; labels, LENS in the focus band only; STEPS' page in STEPS (`test_time_kit`) |
| AC-3: four pages | Pass, with D2 | `time-fm` reference; bands past the length ZERO-LINE only; label stays white (D2, confirmed) |
| AC-3b: STAGE truthful | Pass | five STAGE PNGs byte-identical; `test_stage_truthful`; STAGE KIT LANE changes after edits (`check_app_sim.py time`) |
| AC-4: navigation | Pass | ENV / HOME, STAGE equal pixel for pixel after the round trip, ENV lit, ENV again nothing, focus changes at once |
| AC-5: TIME knobs | Pass | snare chance 0 → `hitsince1` 0; hat JITTER 100 → `devmax2` > 1 334; DRAG +10 → `kit_dev1` 1 103; deltas kept per instrument while PENDING; held step keeps lock / chance |
| AC-6: no regression | Pass | earlier scripts unchanged; sizeof 13 000 → 13 064; RAM code 18 420 B / 30 all RAM; app-device built, not installed; 19 mutations caught (≥ 8) |
| AC-7: Carlos looks and listens | Pass | approved at the checkpoint (`make demo-time`) |

## Accomplishments

- Per-instrument chance with its own hash, independent of the step's roll (joint-independence test catches a hash without the instrument).
- One drawing (`fill_page`) for the STAGE and TIME: the screens cannot disagree about JITTER or chance.
- The cost model fixed: the merge's bounce write was bounded @12, runs up to 33 times (`SEQ_LOOP_TRIPS` reordered).
- 19 mutations caught (core 8, ui 7, app 4); one equivalent mutant (M1, the salt) explained and replaced by M1b.

## Verification Results

`make test` 0 (goldens, ui golden 7 scenes on gcc and clang, simulator stage/audio/controls/steps/keys/time, `time ok`), `make sanitize` 0, `make target` 0 (13 064), `make cost` 0 (sequencer 230.3 / 240, render 3 058.9 / 3 063), `make app-device` 0 (not installed; image 111 792 B), `make demo-time` 0. Detail: 03-06-EVIDENCE.md.

## Deviations from Plan

| Type | Count | Impact |
|------|-------|--------|
| Auto-fixed | 4 | 1/32 step half step in the test (48 ticks, not 24); `% 100` → multiply-shift; Makefile `UI_SCENES` missed in a commit (78b78a9); `hitsince0 >10` → `>4` (kick bounces cut by the next kick) |
| Decisions escalated | 1 | cost over the lines → Carlos: SEQ 220 → 240 from the reserve |
| Interpretations | 2 | D1 drop instead of chance in storage; D2 no dimmed label (plan's AC-3 said dimmed) |

Demo: the snare dragged 22 ms, not 30 (past the ±25 ms LENS the dots sit on the band edge).

### Deferred Items

- TIME page 2 (RICOCHET figure: grav, bounce, count, decay): 03-07.
- CPU margin: render 3 058.9 / 3 063, reserve 8.3 %; M0 calibration decides (03-08).
- TRACK chance on FM / CLOUD / TAPE is rolled but silent until phase 4.

## Skill audit

/dsp-implementer loaded for Task 1 (C99 per SPECIAL-FLOWS); /rt-safety-reviewer run on the core/ diff (S1 0, S2 0, S3 0, approved; EVIDENCE). /dataviz optional, not loaded: the AC-18 rules (labels, colour never the only cue) checked in `check_stage_png.py`. No gap.

## Next Phase Readiness

**Ready:**
- 03-07 TIME page 2: `screen` and ENV in place (ENV in TIME is a no-op, waiting for page 2); `rico` fields and count knob exist.
- 03-08 [M0]: nothing new to measure on the device beyond 03-05's list; ENV / HOME platform use checked (HOME only in the restore dialog).

**Concerns:** reserve down to 8.3 %.

**Blockers:** None for 03-07. 02-05 and 03-08 wait for Carlos to open M0.

---
*Phase: 03-relogio-sequenciador-e-kit, Plan: 06*
*Completed: 2026-12-13*
