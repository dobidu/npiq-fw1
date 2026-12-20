# Enterprise Plan Audit Report

**Plan:** .paul/phases/05-desvio-de-sinal/05-02-PLAN.md
**Audited:** 2026-12-20
**Verdict:** conditionally acceptable → ready after the upgrades below

---

## 1. Executive Verdict

Conditionally acceptable. The architecture (master-only chain between the mix and the limiter, block in the
pattern, take at call start, tick-aligned control, bypass at 0) is right and follows the 05-01 shape. But the plan
left its own pass/fail numbers to a document written during APPLY, did not define what happens when a stage turns
on or off (a fixed-delay wow line and a cubic curve are not identity at amount 0: clicks), and let a single NaN
poison WEAR's state for good. I would not approve it before those three are fixed; they are now in the plan.

## 2. What Is Solid

- WEAR 0 skips the chain: every existing golden is protected by construction, and the golden list is explicit.
- One helper call inside `bus_chunk`: keeps the render loop's register allocation (the 05-01 lesson, +172 cycles).
- Control on a tick aligned to an absolute frame counter: the proven pmod pattern for block independence.
- Aliasing for rate/bits declared as the effect and reported, not hidden: matches HANDOFF §5.4 ("escolha, não
  acidente"); saturation measured against the 04-04 threshold with the plain curve beside ADAA1.
- Budget lines and limiter explicitly out of bounds; decisions routed to the checkpoint.

## 3. Enterprise Gaps Identified

1. Pass/fail numbers (macro stretches, stage ranges, AC-3 targets) deferred to docs/WEAR.md written during APPLY:
   targets could be tuned to the result.
2. Discontinuity at amount 0 and on/off: wow/flutter adds a base delay, the cubic changes small signals, the
   compressor's static curve; "skip at amount 0" as written would step when the smoothed amount is still non-zero.
3. Stale state on turn-on (ring, S&H, ADAA history, envelope from minutes ago).
4. Non-finite input: the limiter survives NaN, but WEAR's recursive state (ADAA history, envelope, ring) would hold
   it forever — permanent silence after one bad sample.
5. Noise seeding ambiguous ("the engine's seed": the KIT's, reapplied at each start) — couples WEAR to KIT state
   and to transport.
6. RAM ≤ 900 B stated but not enforced; nothing tells 05-03/05-04 what is left.
7. Division count ambiguous (ADAA per channel).
8. Golden switch frame could hide tick-alignment bugs if it lands on a tick boundary; ramp-out not in the golden.
9. Cost printed as one number: the checkpoint cannot choose cuts without per-stage figures.
10. `npiq_log2` domain (≤ 0, NaN) unspecified.

## 4. Upgrades Applied to Plan

### Must-Have (Release-Blocking)

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | Numbers decided during APPLY | AC-2, AC-3 | Macro stretches and every stage's target fixed in the plan (drive, harmonics, hold rate, bits/levels, wow/flutter cents, hiss/crackle, compressor curve and times) |
| 2 | Clicks at on/off; stale state | AC-4, Task 1 | Continuity at amount 0 (dry→wet crossfade for saturation and wow, ratio → 1, level → 0); skip only when target and smoothed amount are 0; ramp-out step ≤ 1e-3; cleared state on turn-on |
| 3 | NaN poisons state | AC-4, Task 1 | Entry sanitising (NaN → 0, ±Inf/huge → ±1e30); NaN-burst recovery test |

### Strongly Recommended

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | Noise seed coupling; per-stage cost | Task 1, Task 2 | Own LCG seeded at init only; cost printed per stage |
| 2 | RAM not enforced | Task 1 | Static assert ≤ 900 B; make target prints what is left |
| 3 | Division count | Task 1 | ADAA: one division per channel per sample; nothing else per sample |
| 4 | Golden coverage | Task 1 | Switch frame not a multiple of 32; second switch back to 0 (ramp-out and skip in the golden) |
| 5 | log2 domain | Task 1 | x ≤ 1e-30 and NaN → −100, tested |
| 6 | Mutants for the new rules | Task 1, verification | +3 mutants (sanitising, turn-on reset, skip while ramping); ≥ 17 |

### Deferred (Can Safely Defer)

| # | Finding | Rationale for Deferral |
|---|---------|----------------------|
| 1 | Oversampling the whole chain | Out of CPU reach (120 % already); ADAA covers the only gated non-linearity |
| 2 | Stereo-decorrelated wow/flutter | Aesthetic choice; linked L/R keeps the image stable; revisit after listening |
| 3 | Compressor sidechain filter (HPF) | Not in HANDOFF; the checkpoint listening decides |

## 5. Audit & Compliance Readiness

Evidence: golden (with switch and ramp-out), per-stage measured numbers against pre-fixed targets, mutants,
per-stage cost, aliasing report, RT review, EVIDENCE.md. Silent failures: NaN poisoning and stale state were the
two silent paths; both now tested. Reconstruction: `wear_applies` counter plus the block copy show what the render
used. Ownership: budget and aliasing verdicts stay with Carlos at the checkpoint.

## 6. Final Release Bar

Must be true: old goldens unchanged; wear_beat stable under every split; every AC-3 number met or reported as a
deviation; no click at on/off; NaN recovers; RAM assert holds. Remaining risks: CPU (WEAR likely over 230, whole
render already 120 %) and engine RAM headroom for 05-03/05-04 — both decided at the checkpoint with numbers. With
the upgrades applied I would sign it.

---

**Summary:** Applied 3 must-have + 6 strongly-recommended upgrades. Deferred 3 items.
**Plan status:** Updated and ready for APPLY

---
*Audit performed by PAUL Enterprise Audit Workflow*
*Audit template version: 1.0*
