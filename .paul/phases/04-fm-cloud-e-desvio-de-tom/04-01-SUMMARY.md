---
phase: 04-fm-cloud-e-desvio-de-tom
plan: 01
subsystem: core (pitch: TUNING tables, note to frequency, per-voice DRIFT, glide, vibrato)
tags: [c99, pitch, tuning, drift, glide, vibrato, host-first]

requires:
  - phase: 03-07
    provides: core/util (npiq_exp2, npiq_sin_turn, npiq_rng), the cost model, the symbol check, the test harness
provides:
  - npiq_tuning / npiq_tuning_bank: 8 factory tables (12-TET, just, Pythagorean, meantone, 4 authorial = 12-TET) and 8 user tables, offsets in hundredths of a cent
  - npiq_pitch_cents / npiq_pitch_inc: note + table + reference + extra cents → turns per sample, clamped to [1e-6, 0.45]
  - npiq_pmod: per-voice DRIFT (two-pole filtered noise, soft limit, seeded), linear glide, delayed vibrato with fade-in; 32-sample control tick, block-size independent
  - npiq_pmod_run_inc: increment per sample (geometric ramp between ticks) for the oscillators of the FM / CLOUD plans
affects: [04-02+ FM 4-op engine (one pmod per voice, 18.0 cycles/frame), CLOUD, PITCH screen, MTS SysEx (writes user tables)]

tech-stack:
  added: []
  patterns:
    - "control values computed at the next tick boundary (lookahead), ramped between ticks: block-size independence by construction"
    - "outer loop per tick, inner loop per sample, so the cost model counts the tick once per tick"
    - "init loops through a volatile pointer so the target compiler does not emit memset"

key-files:
  created: [core/pitch/tuning.h, core/pitch/tuning.c, core/pitch/pmod.h, core/pitch/pmod.c, tests/test_pitch.c, host/pitch_demo.c, tests/check_pitch_wav.py, docs/PITCH.md, .paul/phases/04-fm-cloud-e-desvio-de-tom/04-01-PLAN.md, .paul/phases/04-fm-cloud-e-desvio-de-tom/04-01-AUDIT.md, .paul/phases/04-fm-cloud-e-desvio-de-tom/04-01-EVIDENCE.md]
  modified: [Makefile, tests/sizeof_engine.c, docs/CORE.md, docs/BUDGETS.md, CHANGELOG.md]

key-decisions:
  - "Carlos (plan): phase 4 host work before M1, risk accepted; 04-01 = pitch core without an engine; FM = own 4-op in C99; voice counts from measured cost"
  - "Carlos (checkpoint): ranges, reference-note rule, authorial tables = 12-TET until defined, D1–D5 confirmed"
  - "DRIFT through two cascaded one-poles (one pole leaves 15.6 % of the power above 4R), RMS 0.5 before the soft limit"

patterns-established:
  - "pitch measured from zero crossings of a test sine, pure Python, within 0.005 cent"

duration: one session
started: 2026-12-13T22:41:17-03:00
completed: 2026-12-14T12:58:13-03:00
description: "The pitch core: TUNING tables, note to frequency, per-voice DRIFT, glide and vibrato, host-tested and heard on a test sine"
type: Summary
about: "npiq FW-1"
---

# Phase 4 Plan 01: the pitch core — Summary

**core/pitch/ turns a note, a TUNING table and a reference note into an increment per sample within 0.006 cent, and
moves it per voice with DRIFT, glide and vibrato on a 32-sample tick, the same at any block size. Cost 18.0
cycles/frame per voice (16 % of the FM line at ×2), 100 B per voice. Heard and approved on a test sine; no engine
uses it yet; nothing installed (M0 held).**

## Performance

| Metric | Value |
|--------|-------|
| Duration | one session (plan, audit, apply, checkpoint) |
| Tasks | 3 auto + 1 checkpoint, all done |
| Commits | db8c7d5 (Task 1), 4fd2b8f (Task 2), 448c223 (Task 3) |

## Acceptance Criteria Results

| Criterion | Status | Notes |
|-----------|--------|-------|
| AC-1: tables are the intervals they name | Pass | every offset within 0.005 cent of libm from the ratios; spot values hand-written; meantone anchor −3.42 (audit fix) |
| AC-2: note → frequency | Pass | 16 tables × 12 refs × 128 notes × 17 extra values; worst 0.0061 cent; the reference keeps its 12-TET pitch exactly |
| AC-3: user tables safe to write | Pass | ±200.00 cent clamp, degree 0 forced, factory slots and bad indexes refused |
| AC-4: DRIFT bounded, seeded, slow | Pass | never above D; RMS 0.584–0.595 D; power above 4R ≤ 0.0067 (limit 0.05); seeds uncorrelated (r = −0.0094) |
| AC-5: glide on time | Pass | landing within 32 samples, monotone, no overshoot; retarget monotone; non-legato exact |
| AC-6: vibrato after its delay | Pass | zero before, start ≤ 33 samples after, peak ≤ depth, fade, rate within 1 % |
| AC-7: block-size independence | Pass | bit-identical at 1, 7, 64, 128, 256, 1 000, random; inc path within 0.0057 cent |
| AC-8: nothing regresses | Pass | goldens d065e8d6 / 8f882216 / UI 9 scenes; render 3 060.5 / 3 063; no line moved; sizes in BUDGETS.md; app-device built, not installed; 13 mutations caught |
| AC-9: Carlos listens | Pass | approved 2026-12-14 (make demo-pitch); 66 segments, notes within 0.005 cent |

## Accomplishments

- One pitch path for every voice: table lookup, cents, `npiq_exp2`, with no libm and no writable globals.
- Per-voice modulation that is exact at any block size, ready for the FM engine to call once per voice.
- A listening demo with an automatic pitch check, so the scales are measured before they are heard.

## Files Created/Modified

| File | Change | Purpose |
|------|--------|---------|
| core/pitch/tuning.h, tuning.c | Created | TUNING tables, user bank, note → cents → increment |
| core/pitch/pmod.h, pmod.c | Created | DRIFT, glide, vibrato per voice; run (cents) and run_inc (increment) |
| tests/test_pitch.c | Created | AC-1 to AC-7 (455 833 checks) |
| host/pitch_demo.c, tests/check_pitch_wav.py | Created | `make demo-pitch`; scales in `make test` |
| tests/sizeof_engine.c | Modified | sizes of npiq_pmod and the bank |
| Makefile | Modified | sources, test_pitch, pitch_demo, demo-pitch, cost entry, target sizes |
| docs/PITCH.md, CORE.md, BUDGETS.md, CHANGELOG.md | Created/Modified | design, contract, cost and RAM, changelog |

## Decisions Made

| Decision | Rationale | Impact |
|----------|-----------|--------|
| Two-pole DRIFT with normalised RMS | one pole leaves 15.6 % above 4R (audit) | slow walk, 0.63 % above 4R |
| Geometric ramp of the increment between ticks (run_inc) | linear in cents = constant ratio; two exp2 a tick, one multiply a sample | 18.0 cycles/frame per voice |
| Lower clamp 1e-6 on the increment (RT-01) | no denormal at extreme low pitch | +0.1 cycle/frame |
| One pmod per voice, not per operator | the cost: four would take 64 % of the FM line | FM plan decides, or asks for cycles |

## Deviations from Plan

| Type | Count | Impact |
|------|-------|--------|
| Auto-fixed | 5 | D1–D5, all confirmed by Carlos |
| Scope additions | 0 | — |
| Deferred | 3 | from the audit (below) |

- D1 short glide uses one tick when closer than a jump; D2 legato retarget holds the ramp; D3 vibrato clamped to
  depth; D4 loop shape for the cost model; D5 zero crossings instead of FFT peak.
- Deferred (audit): MTS octave mapping (MTS plan), concert pitch ≠ 440, glide curve shapes (FM plan).

## Issues Encountered

| Issue | Resolution |
|-------|------------|
| memset emitted on the target for bank init | volatile pointer loop |
| M_PI undeclared under c99 | local T_PI |
| tick counted 256× by the cost model | outer/inner loop split |

## Next Phase Readiness

**Ready:**
- FM and CLOUD engines can take an increment per sample from npiq_pmod_run_inc.

**Concerns:**
- CPU margin still thin (render 3 060.5 of 3 063); FM voice count must come from its measured cost.
- Aliasing audit is required before phase 4 closes (FM operators).
- Authorial tables 4–7 wait for Carlos (HANDOFF §12 #2).

**Blockers:**
- None for host work; device steps stay [M0].

---
*Phase: 04-fm-cloud-e-desvio-de-tom, Plan: 01*
*Completed: 2026-12-14*
