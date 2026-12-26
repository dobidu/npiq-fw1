---
phase: 06-tape-e-glitch
plan: 06
subsystem: core/tape (record path), tests, aliasing gate
tags: [tape, punch-in, punch-out, overdub, crossfade, half-band, golden, mutation, c99]
requires:
  - phase: 06-tape-e-glitch
    provides: R4 measured by 06-05 (tape_tone jump, alias-phase6), decision 4a
provides:
  - punch fade in core/tape (pw 0->1 at a mid-loop arm, 1->0 over a 32-sample tail at a disarm; pw = 1 the old write, bit for bit)
  - the record decimator running whenever the TAPE plays (primed at an arm)
  - test_punch (model of the write within 1 LSB, transitions, block sizes 1-4096, seam through a fade)
  - alias-phase6 gating R4's punch rows (exit 1 over the restart bound)
  - 9 punch mutants; 458/458 over 14 scripts
affects: [M0 (TAPE cost 1 199.9 static), phase 7 (USB input to the TAPE goes through the same write)]
key-files:
  created: [.paul/phases/06-tape-e-glitch/06-06-EVIDENCE.md]
  modified: [core/tape/tape.c, core/tape/tape.h, tests/test_tape.c, tests/mutate_tape.py, tools/alias/tape_aliasing.py,
             tests/golden/tape_beat.sha256, tests/golden/tape_slices.sha256, tests/golden/tape_glitch.sha256,
             tests/golden/README.md, docs/ALIASING.md, docs/TAPE.md, docs/BUDGETS.md, CHANGELOG.md]
key-decisions:
  - "The tail is a counter with rec IDLE (enum npiq_tape_rec unchanged; app/ untouched)"
  - "A tail starts only if the TAPE was playing at the last call (wasp): a disarm arriving with play gives none"
  - "Goldens approved: tape_beat c88473b1, tape_slices 81ce2726, tape_glitch 0bad5489"
  - "Stop or panic while armed keeps cutting with no fade (0.07965 reported, no plan)"
patterns-established:
  - "Two passes sharing a ramp: the producer counts, the consumer re-derives from a chunk-start snapshot over the same samples"
  - "A golden prediction miss is traced (debug render copy, line dump, read-head log) before any regeneration"
duration: ~3h
completed: 2026-12-26
description: "TAPE punch-in and punch-out without a step: 32-sample punch fade with a disarm tail and a primed decimator; R4 0.0576 -> 0.00520, gated"
type: Summary
about: "npiq FW-1"
---

# Phase 6 Plan 06: Punch-in/out without a step (R4) Summary

**Arming or disarming the TAPE's overdub mid-loop no longer prints a step into the line. The punch-in goes from
0.0576 to 0.00520 (a sine's own 2nd difference is 0.00507) and the punch-out to 0.00128, under 06-01's restart bound
0.01112, and `make alias-phase6` now fails if either goes over it.**

## Performance

| Metric | Value |
|--------|-------|
| Duration | ~3h (plan, audit, apply, unify) |
| Completed | 2026-12-26 |
| Tasks | 2 auto + 1 checkpoint |
| Files modified | 13 + EVIDENCE |

## Acceptance Criteria Results

| Criterion | Status | Notes |
|-----------|--------|-------|
| AC-1: golden prediction committed first | Pass | 5d2c3bb before any core/ edit. The set of moved goldens was exact; the first-diff bracket was wrong for 2 of 3 (deviation 1) |
| AC-2: punch-in and punch-out leave no step | Pass | test_punch 0.00415; alias-phase6 punchin 0.00520 (13), punchout 0.00128, gated; dub 100 / input 0 bit for bit |
| AC-3: steady writing unchanged | Pass | pw = 1 uses the old expression; every non-TAPE golden is bit for bit; a first pass is never faded |
| AC-4: decimator primed, output unchanged while disarmed | Pass | The decimator runs while playing; disarmed goldens (KIT, FM, …) are bit for bit; it rests while stopped |
| AC-5: tests, mutants, RT, budgets | Pass | 9 new mutants caught, 458/458 in all; RT approved with S3; cost and RAM stated; no line moved |
| AC-6: Carlos hears it, the phase closes | Pass | Checkpoint "1) sim; 2) faz como você recomenda." |
| AC-7: every transition defined | Pass | FIRST, WAIT, re-arm in the tail, erase, panic, stop, the seam through a fade: all in test_punch |
| AC-8: no app/ or ui/ change | Pass | The enum keeps 4 values; 34 UI scenes are bit for bit |

## Accomplishments

- **Punch fade:** `s = old + pw × (in × SCALE × input + old × (dub − 1))`, pw over NPIQ_TAPE_RAMP, with a 32-sample
  tail at a disarm and a re-arm in the tail rising from where pw is. At pw = 1 the write is the old one, bit for bit.
- **Primed decimator:** it runs whenever the TAPE plays, so an arm mid-loop no longer resumes from stale state.
- **Goldens:** only the disarm's tail moved them. In the line, exactly positions 4615–4643 changed.
- **R4 closed** in the phase 6 aliasing table, and gated.

## Task Commits

| Task | Commit | Description |
|------|--------|-------------|
| Plan / audit | f73ee99, 5dfeee6 | PLAN; AUDIT (4 must-have, 5 strongly-recommended) |
| Golden prediction | 5d2c3bb | committed alone, before core/ |
| Task 1 | 63ee853 | core/tape punch fade + primed decimator, test_punch, 3 goldens regenerated |
| Task 2 | 5c56894 | R4 gated, 9 mutants, cost/RAM, docs |
| Checkpoint | 405a612, c735194 | STATE at the checkpoint; Carlos's answers |

## Decisions Made

| Decision | Rationale | Impact |
|----------|-----------|--------|
| The tail is a counter, rec IDLE | app/ reads `enum npiq_tape_rec` (audit M1) | The screens show idle for 1.45 ms |
| Play counts, rec re-derives pw from a snapshot | One owner of the counters; same half-rate samples (audit M2) | An erase mid-chunk is harmless (RT-01 S3, commented) |
| The seam keeps 1 + pw × (dub − 1) | The weight of what the write keeps (audit M3) | The same as dub at pw = 1 |
| A tail only after a playing call (`wasp`) | A disarm arriving together with play would write 32 samples at the restart | Found by test_punch |
| The stop or panic cut stays (Carlos) | A fix needs a tail while stopped; a panic is an emergency | 0.07965 reported |

## Deviations from Plan

| Type | Count | Impact |
|------|-------|--------|
| Prediction text corrected | 2 | No code impact; traced before any regeneration |
| Auto-fixed | 3 | Essential (a test-found bug, mutant coverage) |
| Estimate missed | 1 | Cost +52.7 against +1.5 estimated (static bound) |

1. **The plan said B moves the first pass's samples.** It moves none: every golden arms before the transport starts.
   This was corrected in the prediction itself, before any code.
2. **The first-diff bracket (within 10 ms of the disarm) held only for tape_beat.** tape_slices (385041) and
   tape_glitch (265392) differ at the tail span's next read: at 100 % speed the read head runs 3 ahead of the write
   head. Proven with a debug render copy (scratchpad) that logs the read head and dumps the line: only positions
   4615–4643 differ.
3. **A tail at a restart** (auto-fixed): a disarm reaching `npiq_tape_begin` together with play started a tail.
   The tail now needs `wasp`.
4. **The seam mutant survived** (auto-fixed): test_punch gained a fade through the loop start (seam 0.734375).
5. **Old mutant patterns** (auto-fixed): three moved with the code. "Ramps frozen while not writing" became
   "while stopped", and test_ramps gained the stopped check.
6. **Cost:** the static model counts the seam branch and the faded write's branch on every sample. TAPE goes
   1 147.2 → 1 199.9 and the render ×2 is 216 %. No line moved; the TAPE's cost is decided at M0 (3a).
7. **The stop/panic step was measured in test_punch**, not tape_tone.

### Deferred Items

- A stop or panic while armed: the write is still cut with no fade (0.07965). Kept by Carlos; no plan.

## Issues Encountered

| Issue | Resolution |
|-------|------------|
| The mutant total was first written as 467 | Recounted: 458 (449 + 9); the evidence and the commit were amended before the checkpoint |

## Next Phase Readiness

**Ready:**
- Phase 6 is closed on the host: TAPE engine, slices, glitch, screens, audits, and punch-in/out clean.
- The USB input to the TAPE (phase 7) writes through the same faded write.

**Concerns:**
- TAPE cost 1 199.9 static (1 200 % of its line); render ×2 216 %. M0 calibrates.
- A stop or panic while armed leaves a step in the line (accepted).

**Blockers:** None on the host. [M0] steps stay open: key pressure and real RAM on the device.

Skill audit: /dsp-implementer ✓ and /rt-safety-reviewer ✓ were invoked in this plan. /aliasing-auditor ○ was not
re-invoked. R4 was re-measured with 06-05's alias-phase6 (written under that skill's method), and the only change
was gating its punch rows. The gap is recorded in STATE.md.

---
*Phase: 06-tape-e-glitch, Plan: 06*
*Completed: 2026-12-26*
