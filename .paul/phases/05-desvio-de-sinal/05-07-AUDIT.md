# Enterprise Plan Audit Report

**Plan:** .paul/phases/05-desvio-de-sinal/05-07-PLAN.md
**Audited:** 2026-12-23T11:20:00-03:00
**Verdict:** conditionally acceptable → ready after the applied upgrades

---

## 1. Executive Verdict

The plan is conditionally acceptable as written, and ready once the upgrades below are applied.

The structure is sound:
- deferred items are closed one by one;
- the grid is fixed before measuring;
- the WEAR option is decided by Carlos before it reaches `core/`;
- budget lines stay with Carlos.

As written, though, three statements about the DSP were wrong or incomplete, and one of them would have changed the
echo's sound without anyone being shown:
1. ADAA1 in the echo loop is also a loop filter.
2. ADAA2 needs to be checked in float32.
3. The (a) crossfade comb is measured; (b)'s engage click is measured.

The golden prediction relied on a probe that could only live in `core/`. There was also no undo path for a change
rejected at the checkpoint. With these fixed, I would approve.

## 2. What Is Solid

- **The WEAR decision is made from measurements.** Only the chosen option is built in C, and it is re-measured on
  the real code with a 1 dB agreement rule. This avoids paying cycles for an option that may be rejected.
- **The model is checked against the C as built before it is trusted.** Option (c) must match within 1 dB.
- **D2 does not touch the audio.** It keeps the scope API, uses app-owned memory and adds nothing to the interrupt's
  stack. The monotone property (|r| ≥ the point sample) can be tested exactly.
- **Stop rules hold.** Engine and `.app_ram` overflow goes to XIP or to the checkpoint, and `core/budget.h` lines are
  Carlos-only.
- **The limiter's bit-for-bit path below the threshold is kept, and a test proves it.**

## 3. Enterprise Gaps Identified

1. **ADAA1 in the echo loop is a loop filter, not only an anti-alias.**
   - On the linear part, the first-order mean is (u + u1)/2. That is |H| = cos(πf/(Fs/2)) on every repeat: about
     −2.4 dB a pass at 5 kHz, compounded per repeat.
   - The plan's AC-2 said the change was invisible "where the clip is not reached". S is curved everywhere, so every
     echo setting with feedback changes.
   - Unmeasured and unshown, this is a silent change to the instrument's sound.
2. **ADAA2 is ill-conditioned in single precision.** A double-precision model would predict passes that the float32
   C cannot deliver.
3. **Dry/wet alignment.**
   - (a) delays the wet by about 1 sample against an undelayed dry, which makes a comb at partial amounts.
   - The plan wrongly said there was "no comb" for both options.
   - (b) puts the dry through allpass filters only when engaged. Entering from the bit-exact bypass has a phase
     discontinuity, which is a possible click.
4. **Golden prediction method.** The method was "a counting probe in a host build only, not in core/". The limiter's
   state lives in `core/`, so this could not be done without touching `core/`. Without a credible prediction, the
   rule "only predicted goldens move" is unenforceable.
5. **No undo path for a rejected change.** The goldens are regenerated in Task 1, before Carlos listens. A rejection
   needs a clean revert path, and the project forbids `git stash`.
6. **D2's new cost was unstated.** The clean tap becomes full-rate: 4× the conversions, in XIP, from the interrupt.
   Its RAM also adds to NPIQ_RAM_FREE use.
7. **The limiter hold's audible effect was unreported.** Holding the gain down longer lowers loudness. Carlos would
   hear the moved goldens without the numbers.
8. **The ADAA division and the knee.** Guarding the division and the precision at |u| = 1.5 were unstated for the RT
   review.
9. **Silent tuning risk.** If the real code misses its prediction, nothing forbade adjusting eps or coefficients to
   pass.

## 4. Upgrades Applied to Plan

### Must-Have (Release-Blocking)

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | ADAA1 is a loop filter (gap 1) | AC-2, checkpoint, Task 5 | The bit-for-bit claim is limited to fb 0 and the block at 0. Per-repeat magnitude at 1/5/10 kHz (fb 50/90 %) is measured before and after. Carlos chooses: accept, or give the loss back in the tone coefficient (applied in Task 5) |
| 2 | ADAA2 in float32 (gap 2) | AC-3, Task 2 | (a) is modelled in float32 step by step as the C would compute it. Its eps and verdict come from float32; > 3 dB worse than double is flagged |
| 3 | Crossfade comb of (a), engage step of (b) (gap 3) | AC-3, Task 2 | The comb at 50 % is measured at 5/10/15/20 kHz, and costed with the dry delayed 1 sample. (b)'s engage from bypass is measured against the 05-02 engage step, and the fix is costed if needed |
| 4 | Golden prediction without a core probe (gap 4) | Task 1 | Limiter: each golden scenario is rendered with `--no-limiter`, and identical output means that golden must not move. Echo: send > 0 and fb > 0 means it moves |
| 5 | Undo path (gap 5) | Task 1, checkpoint, Task 5, verification | One commit per change, with its own goldens. A rejected change is undone by `git revert` in Task 5 |

### Strongly Recommended

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | D2 cost and RAM (gap 6) | AC-4 | Full-rate clean tap gets its own row in the SCOPE cost. The `npiq_scope` growth is counted against NPIQ_RAM_FREE |
| 2 | D2 test expectations | AC-4 | The 05-05 ring tests keep their split-independence form, with the new peak content expected by design |
| 3 | Hold loudness (gap 7) | AC-1 | Peak and RMS before/after for each moved golden |
| 4 | Hold state rules | AC-1 | Kept across panic, stop and pattern change as d is. Tested across a chunk edge and at p·g == thr |
| 5 | Division guard and knee precision (gap 8) | Task 1 | RT review item: tested at u = 1.5 ± 1 ulp |
| 6 | No silent tuning (gap 9) | AC-3 | A miss against the prediction is stopped and reported |
| 7 | Echo head at minimum time | AC-2 | The compensated read keeps the lower guard (tested) |

### Deferred (Can Safely Defer)

| # | Finding | Rationale for Deferral |
|---|---------|----------------------|
| 1 | Device cycles of the WEAR options and the new parts | Estimates only before M0, by Carlos's standing rule. They are listed in the cost table |
| 2 | Inter-sample (true-peak) overs after the limiter | The 05-01 contract is sample peak ≤ thr. A true-peak limiter would be a new feature with lookahead latency, not a 05-07 item |
| 3 | Stack depth of the interrupt with the new code | `stack_check` is still deferred project-wide. EVIDENCE gives the objdump frame sizes, as in 05-05 and 05-06 |

## 5. Audit & Compliance Readiness

- **Evidence.** Each change has before/after numbers, and every moved golden has a REASON. The prediction is checked
  against what actually moved. ALIASING.md records each remaining alias with Carlos's decision.
- **Silent failures.** The model-vs-C gate, the miss-stop rule and the golden prediction close the three ways a
  result could drift unseen.
- **Reconstruction.** One commit per change. The grid is committed before the measurement, and each decision is
  recorded in STATE.
- **Ownership.** Every sound change and budget line is Carlos's call at the checkpoint.

## 6. Final Release Bar

- **Must be true:**
  - the echo's per-repeat response is shown and decided;
  - option (a)'s verdict rests on float32;
  - moved goldens equal the prediction;
  - each change is revertible;
  - nothing is written to the device.
- **Remaining risk:**
  - CPU: the render ×2 is already 177 %, so every option adds to an M0 problem.
  - D2 adds interrupt work in XIP while SIGNAL page 1 is open.

With the upgrades applied, I would sign this plan.

---

**Summary:** Applied 5 must-have + 7 strongly-recommended upgrades. Deferred 3 items.
**Plan status:** Updated and ready for APPLY

---
*Audit performed by PAUL Enterprise Audit Workflow*
*Audit template version: 1.0*
