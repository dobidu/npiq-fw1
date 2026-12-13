---
phase: 03-relogio-sequenciador-e-kit
plan: 05
subsystem: core (live notes, clock, seq), app (KEYS mode, real-time recording), ui
tags: [c99, keys, live-notes, spsc, real-time-recording, param-lock, fm1-base-simulator]

requires:
  - phase: 03-04
    provides: STEPS' edit queue + preview, the lock reach in samples, key LEDs, the handover
provides:
  - a live-note queue UI -> render in core/ (16, SPSC), taken at a block start before the sequencer's events (8 a block, one per KIT voice), with a stamp ring back (nearest step + DEVIATION in samples, exact)
  - npiq_seq_where, npiq_clock_samples_ahead / _since (exact for j <= 384 ticks)
  - KEYS mode: KIT on white keys 1-8, TRACKS 1-3 as notes from F3 with octave -2..+2, SEL + OP focus, KEYS LEDs
  - REC tap arms (red rec pictogram), hold stays the LAYER
  - real-time recording: STEPS_OP_RECORD, the nearest step on with the lock that replays the note where it was heard
affects: [03-06 TIME screen, 03-07 M0 device (velocity, pressure, latency), phase 4 voices for TRACKS 1-3]

tech-stack:
  added: []
  patterns:
    - "render stamps what it played (position computed in the render at the take), the UI turns stamps into edits: what you hear is what is recorded"
    - "recorded notes ride STEPS' queue: applied, previewed and deferred like hand edits (one property test covers both)"
    - "edits carry the take-time context (len, div, half step); refused if the TRACK changed"

key-files:
  created: [app/npiq/keys.c, app/npiq/keys.h, tests/test_keys.c, app/npiq/tests/keys.txt, app/npiq/tests/keys_demo.txt, .paul/phases/03-relogio-sequenciador-e-kit/03-05-EVIDENCE.md, .paul/phases/03-relogio-sequenciador-e-kit/03-05-AUDIT.md]
  modified: [core/engine.c, core/engine.h, core/npiq.h, core/clock/clock.c, core/clock/clock.h, core/seq/seq.c, core/seq/seq.h, core/budget.h, app/npiq/app.c, app/npiq/steps.c, app/npiq/steps.h, app/npiq/units/ui_unit.c, app/npiq/tests/steps.txt, ui/strings.h, tests/test_core.c, tests/test_seq.c, tests/test_engine.c, tests/test_steps.c, tests/check_app_sim.py, Makefile, docs/BUDGETS.md, docs/CORE.md, docs/CONTROLS.md, docs/APP.md, CHANGELOG.md]

key-decisions:
  - "Budget (Carlos): 8 live notes a block from the reserve, 490 -> 427 (8.7 %), KIT 2 640 -> 2 703; test floor 8.5 %"
  - "D-vel, D-share, D-keysled, D-oct, D-rec, D-tie confirmed at the checkpoint (Carlos)"
  - "steps_op 8 -> 20 B to carry the stamp (D1)"

duration: ~1 session
started: 2026-12-13
completed: 2026-12-13
description: "KEYS mode and real-time recording: live notes through core/, stamped where they fell, recorded as steps with the time lock that replays them within 2 samples"
type: Summary
about: "npiq FW-1"
---

# Phase 3 Plan 05: KEYS mode and real-time recording Summary

**The keys play the focus TRACK through a live-note queue in `core/`; the render stamps where each note fell (nearest step, DEVIATION in samples); armed, each stamp becomes a step with the time lock that replays it where it was heard — within 2 samples on the engine and in the simulator.**

## Performance

| Metric | Value |
|--------|-------|
| Duration | one session (2026-12-13) |
| Tasks | 3 auto + 1 checkpoint (approved) |
| Files | 7 created, 25 modified |
| Commits | c4bfcda, 7a2de18 (Task 1), 2028f52 (Task 2), cb6b82f (Task 3), 8b0f114 (evidence) |

## Acceptance Criteria Results

| Criterion | Status | Notes |
|-----------|--------|-------|
| AC-1: live notes reach the render | Pass | push order; 8 a call, one per KIT voice, first waiting note stops the take; full queue −1; panic drops; live hit bit-equal to a step hit; ball cut |
| AC-2: the stamp | Pass | 48 000 stamps = oracle (all within ±half); ties to the later step; clock span exact j ≤ 384 |
| AC-3: KEYS plays the focus TRACK | Pass | map, octave, SEL + OP, LEDs (test_keys, keys.txt, leds lines) |
| AC-4: REC tap / LAYER | Pass | 299 ms arms, 300 ms not, REC + key not; red only in the rec pictogram while armed |
| AC-5: recording | Pass | nearest lock = brute force (300 cases); 200 replays ≤ 2 samples; overdub, 17th lock, TRACK-changed refusal; simulator clap 51.8 ms late → lock 51.7 ms, replay 2 samples |
| AC-6: no regression, cost, latency | Pass | goldens d065e8d6 / 8f882216; cost 3 042.6 / 3 043 (after Carlos's budget decision); RAM code 18 172 B / 30, all RAM; sizeof 13 000; latency ≤ 6.8 ms in the simulator |
| AC-7: Carlos plays it | Pass | approved at the checkpoint (`make demo-keys`) |

## Accomplishments

- A lock-free SPSC note/stamp pair between UI and render, RT-reviewed (S2 fixed: render helpers in RAM; verdict approved with S3).
- `npiq_seq_where`: the step a note is nearest to and its exact DEVIATION in samples, from the same integer clock the sequencer uses.
- Recording reuses STEPS' queue and lock reach, so a recorded step and a hand-locked step are the same object.
- 9 mutations, all caught; one equivalent mutant identified (340 M states) and replaced.

## Verification Results

`make test` 0 (test_keys 457/0; test_seq, test_engine, test_steps; simulator stage/audio/controls/steps/keys; checks), `make sanitize` 0, `make target` 0 (13 000), `make cost` 0 (3 042.6 / 3 043), `make app-device` 0 (not installed; image 109 372 B), `make demo-keys` 0. Detail: 03-05-EVIDENCE.md.

## Deviations from Plan

| Type | Count | Impact |
|------|-------|--------|
| Auto-fixed | 3 | event copy became memmove (live hits written straight into `ev[]`); per-call limit counted KIT only; RT-01 render helpers not in RAM |
| Decisions escalated | 1 | cost over the lines → Carlos: reserve 490 → 427 |
| Interpretations | 6 | D1 `steps_op` 20 B; D2 three 03-04 `steps.txt` lines and the steps leds line changed (REC tap and KEYS lights now mean something); D3 on-grid case only in unit test; D4 timed length-change refusal; D5 "oct" in KNOB 3's column; D6 REC tap arms in STEPS too |

**Total impact:** no scope creep; core/ changed only as planned (Task 1). Full tables in 03-05-EVIDENCE.md.

### Deferred Items

- Velocity and key pressure (APP_KEY_SENSE), the device's key-to-sound latency (main loop period), platform-reserved key combos vs KEYS: 03-07 [M0].
- CPU margin zero (3 042.6 / 3 043): calibrated at M0; the choke accounting (~600 cycles) is the first to give back if needed.
- TRACKS 1–3 live notes are stamped and recorded but silent until phase 4.

## Skill audit

/dsp-implementer loaded for Task 1 (C99 adaptation per SPECIAL-FLOWS) and /rt-safety-reviewer run on the core/ diff (report in EVIDENCE). No gap.

## Next Phase Readiness

**Ready:**
- 03-06 TIME screen: the stamps and `npiq_seq_where` give a played note's DEVIATION to draw; the LENS and LANES unchanged.
- 03-07 [M0]: latency, velocity and pressure measurement points named (`app_input_only`, block start).

**Concerns:**
- CPU margin 0.4 line; app RAM +0.45 KiB (fine).

**Blockers:** None for 03-06. 02-05 and 03-07 wait for Carlos to open M0.

---
*Phase: 03-relogio-sequenciador-e-kit, Plan: 05*
*Completed: 2026-12-13*
