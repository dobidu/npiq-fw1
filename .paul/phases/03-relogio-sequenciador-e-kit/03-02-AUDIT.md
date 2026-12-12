# Enterprise Plan Audit Report

**Plan:** .paul/phases/03-relogio-sequenciador-e-kit/03-02-PLAN.md
**Audited:** 2026-12-13
**Verdict:** conditionally acceptable → ready after the changes below

---

## 1. Executive Verdict

Conditionally acceptable. The plan as first written could not meet AC-06 at its own parameter limits, because
the Q8 interval arithmetic overflowed 32 bits at low gravity. It also left the render open to a division by zero
from one setting (grav 0). Both are fixed in the plan. With them and the threshold, headroom and golden-protection
changes, I would approve it: the plan is host-only, keeps the pinned golden and 03-01's behaviour, and proves
timing against an independent exact oracle.

## 2. What Is Solid

- **Generators sit outside the step queue and are merged at emit time.** Bounces cannot exhaust the 32-event
  queue, and the cut rule ("newer hit ends the older ball") is decided in time order, so it does not depend on
  block size.
- **RICOCHET timing is in ms.** A tempo change cannot move a ball already in flight; this follows the physics
  in HANDOFF §2.
- **Integer timing with a Fractions oracle**, as in 03-01, which already caught real bugs.
- **The engine golden d065e8d6 is protected.** The KIT is rendered by the host tool only; the engine is wired in
  03-03.
- **A blocking listening checkpoint.** M1 is judged by ear, so Carlos hearing the KIT before 03-03 builds on it
  is correct.

## 3. Enterprise Gaps Identified

1. **Q8 overflow.** At I1 = 2000 ms the gap is 22.6 M in Q8; times r_q8 (up to 243) that exceeds 2^32. The
   gaps would be silently wrong at low gravity.
2. **Division by zero.** I1 = 2000/grav, and nothing stopped grav 0, count 0 or out-of-range kit settings from
   reaching the render. A future UI writes these fields.
3. **Oracle ambiguity.** The AC said "exact" without saying whether I1 and r are the user's ms and % or the
   quantized values. The test could pass or fail depending on interpretation.
4. **Inverted direction plus the min-gap stop was underspecified:** which n is used?
5. **The cut rule's correctness depends on an unstated invariant:** every event before a block's end is
   scheduled before that block is emitted.
6. **AC-3's sound checks had no numbers** ("falls", "most of the energy"), so they could not be falsified.
7. **The headroom test covered one case only** (defaults, simultaneous hits). Tune, color and retrigger extremes,
   and SVF resonance, could exceed it.
8. **Denormals.** pi32v2 FTZ is unverified, and a silent SVF could decay into denormals if its state were kept.
9. **The new golden had no protection rule.** d065e8d6 has one.
10. **Choke on the same sample** was undefined.

## 4. Upgrades Applied to Plan

### Must-Have (Release-Blocking)

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | Q8 interval overflow | Task 1 arithmetic | Q7 gaps, a static assert on max I1 x max r < 2^32, and a cumulative-sum bound |
| 2 | Division by zero / unclamped settings | New AC-2b; Tasks 1, 2 | Clamp on write and on read, plus a test that sweeps the extremes of every field and runs the render |
| 3 | Oracle ambiguity | AC-1 | The oracle uses the quantized I1_q7 and r_q8/256; the quantization is tested separately |

### Strongly Recommended

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | Inverted n undefined | AC-1 | n is decided by the normal rule, then reversed |
| 2 | Unstated scheduling invariant | AC-2 | Invariant stated, and tested with a negative-DRAG hit before a pending bounce |
| 3 | Unfalsifiable sound checks | AC-3 | Numeric thresholds per instrument, printed with the measured value |
| 4 | Headroom covers one case | AC-3 | Sweep over tune, decay, color and retrigger extremes; a per-voice bound by construction |
| 5 | Denormals in an idle filter | AC-3, Task 2 | Going idle zeroes the filter state |
| 6 | KIT golden unprotected | AC-4, Task 2 | `make test` only compares; re-pinning only through `make golden-kit`, recorded in the evidence |
| 7 | Same-sample choke undefined | AC-3 | Both play in instrument order; documented in docs/KIT.md |

### Deferred (Can Safely Defer)

| # | Finding | Rationale for Deferral |
|---|---------|----------------------|
| 1 | Per-step RICOCHET settings via param-lock | Not needed for AC-06 or M1; the lock table has room for it later |
| 2 | Required aliasing audit of hats and click | SPECIAL-FLOWS requires it in phases 4/5; this plan includes an optional measurement |
| 3 | RICOCHET heard on non-KIT voices | No FM/CLOUD voice exists yet; their timing is still covered by event tests |
| 4 | Cost calibrated on the device | 03-04 / 02-05 [M0]; the ×2 factor covers it until then |

## 5. Audit & Compliance Readiness

- **Evidence:** EVIDENCE.md with every AC, measured thresholds, negative checks, the RT review, cost and RAM.
  The KIT golden is re-pinned only through a recorded explicit step.
- **Silent failures:** overflow and division are now prevented by asserts and clamps, not by hoping for valid
  input. Dropped and late counters stay from 03-01.
- **Reconstruction:** deterministic renders (golden, gcc = clang, any block size) let any change be bisected.
- **Ownership:** Carlos owns the sound approval (a blocking checkpoint); the device stays untouched before M0.

## 6. Final Release Bar

- **Must be true:** AC-1..AC-6 including AC-2b. make clean test sanitize target cost passes. d065e8d6 unchanged.
  The KIT golden is pinned with gcc = clang. Carlos has approved the sound.
- **Remaining risks:**
  - the KIT's real cycle cost on pi32v2 is a model estimate until M0;
  - FTZ behaviour is unverified (mitigated by floors and zeroed state);
  - RT-01 (UI edits mid-block) still open for 03-03.
- **Sign-off:** I would sign it with those three risks recorded.

---

**Summary:** Applied 3 must-have + 7 strongly-recommended upgrades. Deferred 4 items.
**Plan status:** Updated and ready for APPLY

---
*Audit performed by PAUL Enterprise Audit Workflow*
*Audit template version: 1.0*
