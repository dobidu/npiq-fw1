# Enterprise Plan Audit Report

**Plan:** .paul/phases/04-fm-cloud-e-desvio-de-tom/04-01-PLAN.md
**Audited:** 2026-12-13T23:11:50-03:00
**Verdict:** conditionally acceptable → ready after the upgrades below

---

## 1. Executive Verdict

Conditionally acceptable. Scope is right (engine-independent, goldens protected, no pattern change), but one
acceptance threshold was physically unreachable with the specified filter (AC-4 spectrum), one statistical test
was flaky by design (correlation at slow rates), the note-start behaviour across the control tick was undefined
(audible chirp risk), and the API pushed an exp2 per sample onto every future voice without measuring it.

## 2. What Is Solid

- Engine-independent slice with core, KIT and UI goldens protected by DO NOT CHANGE: zero regression surface.
- Factory tables checked against libm from ratios in the test; core/ stays libm-free.
- Control ticks counted on absolute samples: block-size independence by construction (AC-7).
- Budget lines untouched; cost reported as input to Carlos's later voice-count decision.
- Authorial tables explicitly placeholders, tied to HANDOFF §12 #2.

## 3. Enterprise Gaps Identified

1. AC-4 "< 10 % power above 4·R" with a one-pole OU walk: a first-order Lorentzian leaves 1 − (2/π)·atan(4) = 15.6 %
   above 4·fc. The test would fail or be tuned until it passes.
2. AC-4 correlation |r| < 0.1 at R = 0.05 Hz over 10 min: ~190 correlation times, spread of r ≈ 0.07; a fixed seed
   could fail by chance and a "passing" seed proves nothing.
3. Note start: a per-sample ramp between ticks means a non-legato note would slide from the previous pitch for up
   to 32 samples (a chirp on every note). Undefined in the plan.
4. Glide landing "exactly" while accumulating a float step: drift by rounding; must be assigned.
5. API cost: per-sample cents forces each voice to call exp2 per sample (~44 k/s per voice); the cost entry would not
   see it.
6. User tables written by the UI while the render reads: torn table possible once wired; contract not stated.
7. Factory values verified only against the same ratio list as written: a wrong ratio in both passes.
8. RAM per voice and bank not reported (budget accounting gap).
9. The demo's automated check covered scales only; drift and glide relied on ears.

## 4. Upgrades Applied to Plan

### Must-Have (Release-Blocking)

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | Spectrum threshold unreachable with one pole | AC-4, Task 2 | Two cascaded one-poles at R (0.6 % theoretical above 4R), threshold 5 %, derivation in PITCH.md |
| 2 | Correlation test flaky at slow rates | AC-4 | Tested at R = 1 Hz over 10 min; slow-rate RMS on 3 fixed seeds |
| 3 | Note-start chirp across the tick | AC-5, Task 2 | Non-legato note sounds at target from its first sample; ramp restarts at the note |

### Strongly Recommended

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | Glide landing by accumulation | AC-5 | Landing value assigned, bit-exact |
| 2 | exp2 per sample pushed onto voices | AC-7, Task 2 | npiq_pmod_run_inc (exp2 per tick, linear increment ramp, ≤ 0.1 cent at fastest settings); cost entry on it |
| 3 | Bank write concurrency contract | AC-3, Task 1 | Not for the audio path; tunings reach the render through the handover |
| 4 | Independent spot values for factory tables | AC-1, Task 1 | Literal anchors (just M3/5th, Pythagorean M3, meantone 5th/M3) |
| 5 | RAM accounting | AC-8, verification | sizeof(pmod), bank RAM, rodata on host and target in BUDGETS.md |
| 6 | Demo check scales only | Task 3, verification | Glide endpoints and drift bound checked in the WAVs |

### Deferred (Can Safely Defer)

| # | Finding | Rationale for Deferral |
|---|---------|----------------------|
| 1 | MTS octave messages address absolute pitch classes; tables are relative to a reference | MTS parser is a later phase-4 plan; mapping = write with reference 0, noted there |
| 2 | Adjustable concert pitch (A4 ≠ 440) | Not in HANDOFF §5.3; a single constant makes it trivial later |
| 3 | Exponential (constant-ratio) glide option | Linear in cents already equals constant ratio per time; only curve shape options remain, a sound-design choice for the FM plan |

## 5. Audit & Compliance Readiness

Evidence: tests on gcc and clang, symbol checks on target, RT report and mutation list in 04-01-EVIDENCE.md,
WAV checks with expect.json. Silent failure prevention: clamps return counts, out-of-range index falls back to
12-TET deterministically. Reconstruction: seeds fixed, outputs bit-identical across block sizes and compilers.
Ownership: Carlos approves by ear (AC-9) and owns the authorial tables and later voice counts.

## 6. Final Release Bar

Must be true: all ACs including the audit-added ones pass, goldens unchanged, no budget line moved, RT report
clean or S3 only. Remaining risk: target float behaviour (no FTZ verified) for the filter states, covered by the
denormal floor rule; real cost known only after the M0 calibration. Would sign with the upgrades applied.

---

**Summary:** Applied 3 must-have + 6 strongly-recommended upgrades. Deferred 3 items.
**Plan status:** Updated and ready for APPLY

---
*Audit performed by PAUL Enterprise Audit Workflow*
*Audit template version: 1.0*
