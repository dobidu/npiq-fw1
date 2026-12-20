# Enterprise Plan Audit Report

**Plan:** .paul/phases/04-fm-cloud-e-desvio-de-tom/04-09-PLAN.md
**Audited:** 2026-12-19T23:35:00-03:00
**Verdict:** conditionally acceptable → ready after the upgrades below

---

## 1. Executive Verdict

Conditionally acceptable. The plan's scope matches the phase close, its threshold is fixed before measuring, and it
names the real defect it found (the engine's NULL tuning bank). Four things were underspecified enough to fail in use
or in review:
- the KIT measurement method needs a core/ change the boundaries forbid;
- MTS frames arriving while a handover is pending would be dropped (real senders burst);
- single-note changes had no defined base table (render copy vs UI copy);
- MTS absolute pitch classes against the per-TRACK reference note were not specified.

With the upgrades applied I would approve it.

## 2. What Is Solid

- **Threshold fixed in advance and reused from 04-04.** The audit cannot move the goalposts after seeing numbers.
- **Measure-only audit task with fixes deferred to the checkpoint.** It protects the goldens and keeps "accept" an
  explicit, recorded choice (SPECIAL-FLOWS: "remaining aliasing has to be a choice").
- **One normalisation rule for all MTS forms** (absolute offsets, minus C, then clamp). The table invariant
  (degree 0 = 0) holds by construction.
- **Bank handover by req / ack.** It mirrors the existing panic handshake, costs one compare a call, and keeps the
  render's bank changing only at call starts.
- **Parser in core/ without the SDK.** It is testable on the host, under sanitize and by mutation.

## 3. Enterprise Gaps Identified

1. **KIT oversampled render.** `core/voice/kit.c` hard-codes `#define FS 44117.647f` with no guard. A 4× render
   needs a core/ edit (boundary conflict), and it is only valid if every rate-bound constant derives from FS.
2. **Dropped MTS frames.** "Second waits, third refused" loses data under ordinary bursts. Editors send 12–128
   single-note messages back to back; one handover takes a render call (~5.8 ms).
3. **Source of truth for single-note writes** is undefined. Reading the render's bank from the UI is a data race,
   and a stale copy loses earlier writes.
4. **Reference note semantics.** Tables are read as `off[(note − ref) mod 12]`, while MTS gives absolute classes.
   With ref ≠ C the sent scale is rotated. This is correct per the TUNING model, but untested and undocumented.
5. **Ingress.** APP_SYSEX delivers USB frames only; TRS and BLE SysEx never reach the app. Undocumented.
6. **Conversion rounding** was unstated, so the tests' oracles could disagree with the code by one LSB in either
   direction.
7. **RAM code creep.** A parser accidentally marked hot, or linked into the RAM unit, would eat the 1 444 B left.
8. **Phase transition state.** Phase 4 has an [M0] step. How "closed" is recorded was undefined.
9. **Bank lifetime across panic / stop / patch change** was unstated.

## 4. Upgrades Applied to Plan

### Must-Have (Release-Blocking)

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | KIT 4× method needs core/ change | AC-1, Task 1 action / verify | One guarded `NPIQ_KIT_FS` define allowed, goldens checked, only if all rate constants derive from FS; else the predicted-partials method; any core/ line listed in EVIDENCE |
| 2 | MTS frames dropped while a handover is pending | AC-4, Task 3 | Coalescing: all frames are applied to the app's bank and the whole bank is published once; a 128-frame burst test; refusals counted by reason, never partly applied |
| 3 | Single-note base table undefined | AC-4 | The app's bank is the source of truth; every write starts from it |
| 4 | Reference note vs absolute MTS classes | AC-3 | Rule stated (ref transposes the shape); docs; test at ref 0 and ref 4 |

### Strongly Recommended

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | USB-only ingress | AC-2 | Stated in docs/MIDI.md |
| 2 | Parser kept out of RAM code | AC-2 | mts.c not NPIQ_HOT; `.app_ram` must not grow from it |
| 3 | Rounding of the three conversions | AC-2 | Formulas, round half away from zero, literal edge cases |
| 4 | Transition state with [M0] open | AC-5 | "In progress (9/9 host; [M0])"; phase 5 may start on the host |
| 5 | Bank across panic / stop / patch change | AC-3 | Kept; only init resets; tested |

### Deferred (Can Safely Defer)

| # | Finding | Rationale for Deferral |
|---|---------|----------------------|
| 1 | MTS dump request / reply, MTS out | Phase 7 (MIDI); nothing in phase 4 needs to send tunings |
| 2 | Persisting user tables | Phase 7 storage; loss at power-off is documented |
| 3 | Choosing the scale/octave target from the UI (instead of fixed user1) | D-target is confirmed at the plan's approval; a UI choice needs SETUP (phase 7) |

## 5. Audit & Compliance Readiness

**Evidence.** EVIDENCE records:
- the aliasing tables and scripts' command lines;
- the RT review;
- mutants, goldens, cost and RAM;
- emu-smoke output;
- the routed list of open items.

**Silent failures.** Every MTS refusal is counted by reason, and frames are coalesced rather than dropped. Cost over
a line is shown at the checkpoint.

**Reconstruction.** docs/ALIASING.md is rerunnable. The MTS conversions are literal in the tests.

**Ownership.** Each aliasing verdict and D-target are Carlos's, at the checkpoint.

## 6. Final Release Bar

**Before it ships:**
- every AC passes and every golden is unchanged;
- each failing alias source has a recorded decision;
- an MTS-written table is heard within 1 cent;
- nothing is dropped under a burst.

**Risks remaining:**
- user tables are volatile until phase 7;
- the KIT may need the predicted-partials method, which is less direct;
- RAM code headroom stays thin (1 444 B).

I would sign it with the upgrades applied.

---

**Summary:** Applied 4 must-have + 5 strongly-recommended upgrades. Deferred 3 items.
**Plan status:** Updated and ready for APPLY

---
*Audit performed by PAUL Enterprise Audit Workflow*
*Audit template version: 1.0*
