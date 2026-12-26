# Enterprise Plan Audit Report

**Plan:** .paul/phases/06-tape-e-glitch/06-05-PLAN.md
**Audited:** 2026-12-25T22:40-03:00
**Verdict:** conditionally acceptable → ready after the upgrades below (applied)

---

## 1. Executive Verdict

The plan is conditionally acceptable. It closes phase 6 with the same audits as phases 4–5 and keeps core/ frozen
unless a real RT defect forces a change, which is the right default for a closing plan.

As written, it had four release-blocking gaps:
- J1 was gated by a metric (SAR) that does not apply to a non-stationary jump.
- P2's measurement path did not say how a word reaches an engine-less TAPE, or when measurement starts.
- Two checkpoint options (1b, 3b) could drag core work into a "closing" plan with no golden prediction or scope.
- The RT review did not require the single-core interleaving analysis. That analysis is what proves the UI's new
  read side (06-04) safe.

With the upgrades applied, I would approve it.

## 2. What Is Solid

- **The grid is fixed before measurement**, and the threshold (alias_common, unchanged since 04-04) is not to be
  tuned. That is the same discipline 06-01 used, and it leaves an audit trail by commit order.
- **core/ is frozen except for an S1/S2 fix with a golden prediction.** The closing plan cannot silently move the
  audio.
- **The prediction is explicit:** goldens, cost and RAM stated as numbers (9 643.1, 3 062.6, 45 464, 10 224). A
  regression is visible as a number, not a judgement.
- **The mutation script follows mutate_scope.py's proven pattern:** a stale pattern is an error, and the originals
  are restored and touched.
- **Decisions are framed as options** with pros, cons and a recommendation, and the defaults match phases 4–5.

## 3. Enterprise Gaps Identified

1. **J1's gate.** "The jump's spectrum against the threshold": SAR and the largest alias assume a stationary periodic
   input. A crossfaded jump produces sidebands by design, so the gate would fail or be meaningless. The only sound gate is the
   2nd-difference bound used by test_glitch_return and 06-01's restarts.
2. **P2's path.** tape_tone drives an `npiq_tape` with no engine, but the plan said "through the core's own push"
   (`npiq_glitch_push` takes an engine). Two risks follow:
   - an implementer sets gk or the speed directly and bypasses the take, the glide and the ramp;
   - measurement starts inside the 20 ms glide and records a transient as aliasing.
3. **Checkpoint options 1b and 3b were unbounded.** 1b had no golden prediction or test. 3b is a core
   restructuring with cost-model consequences; inside 06-05 it would be done after the audit, unaudited.
4. **The RT review omitted the execution model.** On one core, the DMA interrupt preempts the main loop at any
   instruction. The UI's reads of the line and the words (06-04) are safe only if each load is a single aligned
   instruction and every tear is harmless. Neither was required to be shown.
5. P2 omitted the reverse+half stack, which 06-03 allows.
6. J1 omitted jumps while overdubbing (slice_near), the riskiest jump path.
7. The grid commit order was ambiguous once the audit changed AC-1.
8. A new render.c flag touches a file shared with the goldens; the plan did not require a golden re-check.
9. The RT review's D section did not name the RAM-code / XIP boundary or the float slews' denormal behaviour
   concretely.
10. Where the USB-input decision lands (phase 7 scope vs post-1.0) was not specified.

## 4. Upgrades Applied to Plan

### Must-Have (Release-Blocking)

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| M1 | J1 gated by SAR on a non-stationary jump | AC-1 | J1 is gated on the 2nd-difference bound 0.01112 only; sidebands are reported, not gated; the table says why |
| M2 | P2's word path and start time | AC-1, Task 1 action | Write `NPIQ_GLITCH_WORD(...)` into `glitch_req` and run npiq_tape_begin each block, never set gk or the speed directly. Measurement starts ≥ 8 192 samples after the take |
| M3 | 1b and 3b unbounded | Boundaries | 1b: the clamp only below 0.25, tape_glitch predicted unchanged, a test case, a mutant, P2 re-run. 3b becomes plan 06-06, and phase 6 closes after it |
| M4 | The RT review lacked the execution model | AC-3, verification | State the single-core model; for each UI read, the interleavings and why each is harmless; load and store widths cited from npiq.dis; the UI→audio words' order |

### Strongly Recommended

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| S1 | Grid commit order after the audit | Task 1 action | AC-1, with the audit's additions, is committed with this audit. tape_aliasing.py's header copies it word for word; a difference is a deviation written before the run |
| S2 | P2 without reverse+half | AC-1 | −35 % reverse + half added |
| S3 | J1 without overdub jumps | AC-1 | 16 slice jumps during DUB 50 %, including slice_near, under the same gate |
| S4 | A render.c flag beside the goldens | Task 2 action | `--tape-glitch-slow`, demo only; make test shows every audio golden bit for bit after it is added |
| S5 | RT D section not concrete | Task 2 action | NPIQ_FAR / ram_code_allow cited from app-device. The float slews' ends shown to be exact assignments or above FLT_MIN, with lines cited |
| S6 | Where the decisions are recorded | Success criteria, verification | EVIDENCE, STATE, PROJECT Key Decisions, ROADMAP (2a: phase 7 scope, 2b: Post-1.0). HANDOFF is not edited |

### Deferred (Can Safely Defer)

| # | Finding | Rationale for Deferral |
|---|---------|----------------------|
| D1 | J1 audibility on the device (DAC, speaker) | [M0]; the host bound is the gate, as in 06-01 and 06-03 |
| D2 | Mutants for the new tape_tone modes | tape_tone is a measurement tool, not product code; its results are checked against P1 (P2's 25 % case versus P1's 50 % trend) in EVIDENCE |
| D3 | Re-measuring T1–T5 | No core change since 06-01's measurement for those paths (06-02 and 06-03 added no nonlinear path, per their sections); re-run by alias-tape anyway, and any difference is reported |

## 5. Audit & Compliance Readiness

- **Evidence.** The grid commit precedes the run. EVIDENCE carries the runs, the prediction against the actual,
  the RT-xx table with file:line, and the mutant totals. That is defensible.
- **Silent failures.** A stale mutation pattern errors. A case over the threshold prints FAIL and is reported, not
  hidden. The golden and cost numbers are stated, so drift is visible.
- **Reconstruction.** Commit order (grid, then run), the RT report and the checkpoint answers recorded in four
  places allow the decisions to be reconstructed later.
- **Ownership.** Carlos decides 1–3, budget lines and any core change beyond S1/S2. Claude does not move a line.

## 6. Final Release Bar

- **Before this ships:**
  - the grid is committed before the run;
  - J1 passes its bound or is reported with a cause;
  - the RT verdict is approved, or approved with S3;
  - every mutant is caught;
  - goldens, cost and RAM are as predicted;
  - the checkpoint is answered.
- **What remains if shipped as-is:**
  - P2's images are accepted by ear, not measured on the device;
  - the TAPE's cost stays 11× its line until M0.

  Both are known, documented and owned.
- **Sign-off.** I would sign with the upgrades applied.

---

**Summary:** Applied 4 must-have + 6 strongly-recommended upgrades. Deferred 3 items.
**Plan status:** Updated and ready for APPLY.

---
*Audit performed by PAUL Enterprise Audit Workflow*
*Audit template version: 1.0*
