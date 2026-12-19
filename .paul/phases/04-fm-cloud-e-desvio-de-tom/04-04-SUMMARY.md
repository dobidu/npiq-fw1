---
phase: 04-fm-cloud-e-desvio-de-tom
plan: 04
subsystem: dsp
tags: [cloud, unison, mip-map, svf, tpt, drift, voice-pool, aliasing, cost]

requires:
  - phase: 04-01
    provides: pitch core (TUNING, npiq_pmod, npiq_pitch_inc)
  - phase: 04-02
    provides: the FM voice's patterns (envelopes by formula on the tick, event-vector API, velocity table, cost composition)
  - phase: 04-03
    provides: RAM code line 32 768 (3 304 B left), engine room 6 976 B
provides:
  - core/voice/cloud.{h,c}: the CLOUD voice and its pool (V = N = 2), no engine plays it yet
  - mip-mapped band-limited saw tables (core/voice/cloud_saw.c, 53 KB rodata) and their generator
  - npiq_tan_pi in core/util/dspmath.h (no libm)
  - factory patches OFF, WARM, GLASS, DARK, BREATH
  - make cost checks the CLOUD pool against its waiver (948.0 at x2); make alias-cloud; make demo-cloud; golden cloud_demo
affects: [04-05 CLOUD in the engine and app, M0 calibration, phase 5 WEAR]

tech-stack:
  added: []
  patterns:
    - "every static in a voice file carries its own prefix (cl_): make cost's parser keys on function names"
    - "a losing alternative stays behind an internal switch until the checkpoint, then leaves core/; its numbers stay in EVIDENCE and docs"
    - "a pool's worst case at x2 becomes a waiver in the cost tool, failing if it grows (the FM's and the CLOUD's)"

key-files:
  created: [core/voice/cloud.h, core/voice/cloud.c, core/voice/cloud_saw.c, core/voice/cloud_patches.h, core/voice/cloud_patches.c, tools/tables/gen_cloud_saw.py, tools/cost/cloud_cost.py, tools/alias/cloud_aliasing.py, host/cloud_demo.c, host/cloud_tone.c, tests/test_cloud.c, tests/check_cloud_wav.py, tests/mutate_cloud.py, tests/golden/cloud_demo.sha256, docs/CLOUD.md]
  modified: [core/util/dspmath.h, Makefile, tests/sizeof_engine.c, docs/BUDGETS.md, docs/CORE.md, CHANGELOG.md, tests/golden/README.md]

key-decisions:
  - "Table method over PolyBLEP (Carlos, 2026-12-19): PolyBLEP failed the aliasing threshold and cost more; removed"
  - "V = N = 2 provisional until the M0 calibration; waiver 948.0 at x2; NPIQ_CYC_CLOUD 170 decided at M0"
  - "RAM code (5 416 B against 3 304 B left) decided in 04-05"
  - "DRIFT per oscillator by a walk on the voice pmod's coefficients (D1)"

patterns-established:
  - "aliasing threshold fixed in the plan before measuring; the script fails if it is not met"

duration: ~13h (plan 2026-12-18 23:21 to Task 4 2026-12-19 12:15, with a session break)
started: 2026-12-18T23:21:00-03:00
completed: 2026-12-19T12:30:00-03:00
description: "CLOUD voice on the host: 2 voices x 2 mip-mapped saw/pulse oscillators in unison with per-oscillator DRIFT, a TPT SVF and slow envelopes; aliasing SAR >= 74.5 dB; worst case 930.3 of a 948.0 waiver at x2"
type: Summary
about: "npiq FW-1"
---

# Phase 4 Plan 04: the CLOUD voice, cost and aliasing on the host — Summary

**The CLOUD voice is in core/ (no engine plays it yet): 2 voices of 2 band-limited saw or pulse oscillators by
mip-mapped tables, spread in cents around TUNING's pitch, each with its own DRIFT, through one TPT low-pass with
envelopes on the 32-sample tick. It passes the aliasing threshold (SAR ≥ 74.5 dB) and costs 930.3 cycles a frame at
× 2 in the worst case, accepted as a 948.0 waiver until M0.**

## Performance

| Metric | Value |
|--------|-------|
| Duration | ~13 h wall clock, with a session break |
| Started | 2026-12-18 23:21 (PLAN) |
| Completed | 2026-12-19 |
| Tasks | 4 of 4 (one checkpoint:decision) |
| Files | 15 created, 7 modified |

## Acceptance Criteria Results

| Criterion | Status | Notes |
|-----------|--------|-------|
| AC-1: Unison on TUNING's pitch | Pass | worst 0.0161 cents (limit ±1); spread exact; free-running phase policy written, `phase_reset` flag |
| AC-2: DRIFT per oscillator, repeatable | Pass | peak 30.00 of 30, RMS 18.05, r = −0.075 (limit 0.35); DRIFT 0 = AC-1's pitch; same seed same walk |
| AC-3: Band-limited, two methods measured | Pass | threshold fixed before measuring; table SAR ≥ 74.5 dB, alias ≤ −89.1 dB; PolyBLEP 43.8 dB (9 of 13 fail); switches ≤ 0.04 dB, glide 0.17 dB; PolyBLEP removed after Carlos; rodata 53 084 B vs ≈ 581 KB, XIP note written |
| AC-4: Filter and envelopes | Pass | 0.00084 dB from analytic (tol. 0.01); tan error 3.83e-6; Q 20 bounded, no subnormal state; onset exact; declick; steal order tested; velocity table; glide per voice |
| AC-5: Render contract | Pass | block-size independent bit for bit, gcc = clang; n = 0; invalid events counted; no libc/libm; sizeof 1 148 B ≤ 6 976; RT approved with S3 only |
| AC-6: Cost stated, count chosen | Pass (stop rule) | nothing with V, N ≥ 2 fits 170; one cost round (974.7 → 948.0); checkpoint: V = N = 2, waiver 948.0; final 930.3; KIT + SEQ 3 060.9 and FM 989.1 unchanged |
| AC-7: RAM code measured | Pass (over, deferred) | 5 416 B of render-path .text against 3 304 B left; decided in 04-05; app unchanged (29 464 B) |
| AC-8: Heard, nothing regresses | Pass | demo-cloud 8 files, probes 0.004 cents; golden cloud_demo 03313963 (gcc = clang, re-recorded once at the checkpoint); old goldens and fm hash unchanged; mutations 20 of 20 |

## Accomplishments

- A unison pad voice with per-oscillator DRIFT and a resonant TPT filter, independent of block size, gcc = clang.
- Two band-limiting methods built and measured against a threshold fixed in advance; the table method won on both
  aliasing and cost, and the loser left core/ only after Carlos's decision.
- `make cost` now covers the CLOUD and fails if its pool grows past the waiver.

## Task Commits

| Task | Commit | Type | Description |
|------|--------|------|-------------|
| Task 1: voice and pool | `3f6219e` | feat | cloud.{h,c}, tables, patches, tests, demo, golden |
| Task 2: cost, aliasing, RAM code, RT, mutations | `f8610a5` | feat | cloud_cost.py, cost round, alias-cloud, RT review, 20 mutants, docs, EVIDENCE |
| Task 3: checkpoint | — | decision | Carlos: "aprovado" (table, V = N = 2 with waiver 948.0, RAM code to 04-05) |
| Task 4: decision applied | `42d6b2c` | refactor | PolyBLEP removed, V = N = 2, waiver gate, golden re-recorded once |

## Decisions Made

| Decision | Rationale | Impact |
|----------|-----------|--------|
| Table method, PolyBLEP removed | only method passing the threshold, and cheaper | 53 KB rodata in XIP flash (RT-03, M0) |
| V = N = 2 provisional | nothing fits 170; same treatment as the FM | HANDOFF 5.1's 4 voices not met until M0 says |
| Waiver 948.0 at × 2 | the measured worst case at the checkpoint | `make cost` fails if the pool grows |
| RAM code to 04-05 | the app does not take the CLOUD in this plan | 04-05 must fit 5 416 B or move the line with Carlos |

## Deviations from Plan

| Type | Count | Impact |
|------|-------|--------|
| Design (D1) | 1 | DRIFT per oscillator by a walk on pmod's coefficients, not a full pmod each: cheaper, same behaviour |
| Auto-fixed | 3 | static names prefixed `cl_` (cost parser mixed fm.c and cloud.c); M_PI under -std=c99; demo gains lowered before the golden |
| Scope moves | 1 | docs/CLOUD.md moved from Task 1 to Task 2 |
| Tests added | 2 | cutoff clamp and table choice (mutants the first run would have missed) |

**Total impact:** no scope creep; every deviation recorded in 04-04-EVIDENCE.md.

### Deferred Items

- RAM code of the CLOUD render path (5 416 B vs 3 304 B left): 04-05.
- RT-03: table reads from XIP flash, cache misses not in the cost model: M0 calibration.
- Resonance peak: an alias at −66.5 dB (saw, Q 20, cutoff 8.4 kHz), outside the threshold's conditions: noted.
- `NPIQ_CYC_CLOUD` 170 vs 930.3: decided at M0 with the FM's line.

## Skill Audit

| Expected | Invoked | Notes |
|----------|---------|-------|
| /dsp-implementer | ✓ | Task 1 |
| /aliasing-auditor | ✓ | Task 2; report in 04-04-EVIDENCE.md (also covers phase 4's closing requirement for the CLOUD) |
| /rt-safety-reviewer | ✓ | Task 2; approved with S3 (RT-01..03) |

Skill audit: all required skills invoked ✓

## Next Phase Readiness

**Ready:**
- The CLOUD pool for the engine: event-vector API like the FM's, 1 148 B, cost bounded by constants.
- Factory patches and a demo to tune by ear.

**Concerns:**
- CPU: FM 989.1 and CLOUD 930.3 against lines 230 and 170: the whole split waits on the M0 calibration.
- RAM code over by about 2.1 KB once the CLOUD joins the app.

**Blockers:** none for 04-05 on the host.

---
*Phase: 04-fm-cloud-e-desvio-de-tom, Plan: 04*
*Completed: 2026-12-19*
