# Enterprise Plan Audit Report

**Plan:** .paul/phases/04-fm-cloud-e-desvio-de-tom/04-03-PLAN.md
**Audited:** 2026-12-18
**Verdict:** conditionally acceptable → ready after the upgrades below

---

## 1. Executive Verdict

Conditionally acceptable. The plan wires a tested voice into the engine without moving a budget line and protects
the existing goldens by a silent default patch. As written, it left the engine-side state machine of notes
underspecified: who releases a note, in which order at the same sample, what happens on stop, panic and overflow.
Those are exactly where hung notes, silent drops and block-size dependence come from. With the upgrades applied I
would approve it.

## 2. What Is Solid

- The silent default patch keeps d065e8d6, 8f882216 and the UI scenes byte-identical by construction, and the plan
  proves it before routing anything.
- The patch reaches the render only through the existing pattern handover (RT-01/RT-02), at a block start.
- The cost excess is printed, not hidden, and no line moves without Carlos.
- RAM code is measured on the device build, with a hard stop at the checkpoint if it does not fit.
- core/voice/fm.* is frozen (hash aeb52a04), so 04-02's 26 mutants and ACs still guard the voice.

## 3. Enterprise Gaps Identified

1. Same-sample order of a gate off and the next note on was undefined: with gate = one step it decides whether
   mono-legato ever glides, and an unspecified order is a block-size and compiler hazard.
2. Gate length timing on a tempo or divisor change was undefined.
3. Pending-off storage had no bound and no overflow rule (hung notes or silent loss).
4. Live vs sequenced same note was left as "or, state it as it is": a key-up or a gate could release the other's
   note.
5. Transport stop, panic and pattern handover were not specified for FM: hung notes after stop, panic not
   silencing FM.
6. Carry-over of events past NPIQ_FM_EV_MAX had no stated timing (offset 0 of the next chunk = a DEVIATION shift)
   and no test forcing it.
7. Golden protection relied on the outcome; nothing forbade regenerating an old golden if the hash moved.
8. The FM event bound and the waiver could become second literals in the cost tool, drifting from the engine.
9. A patch index in npiq_pattern could grow the struct silently (project RAM, store map).
10. No counters for carried events, pool refusals or forced offs: silent failures in the field.

## 4. Upgrades Applied to Plan

### Must-Have (Release-Blocking)

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | Same-sample order undefined (1) | AC-1 (new block), Task 1 | ON before previous OFF, written and tested with a mono glide over gate = one step |
| 2 | Pending offs unbounded, gate timing (2, 3) | AC-1, Task 1 | gate taken at note start; named bound with compile-time proof; full table releases the newest note at once, counted |
| 3 | Live vs sequenced ownership (4) | AC-2 | 128-bit owner mask; gate releases only sequencer-owned, key-up only live-owned; tests per case |
| 4 | Stop / panic / handover (5) | AC-4, Task 1 | stop → all_off + clear pending/owner; panic silences FM in the same block; handover never cuts a note |

### Strongly Recommended

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | Carry-over timing untested (6) | AC-4, Task 1 | offset 0 next chunk, counted late, bound written in CORE.md, forced in a test |
| 2 | Golden regeneration not forbidden (7) | AC-3, verification | no GOLDEN_UPDATE for old goldens; git diff tests/golden/ shows only fm_beat |
| 3 | Second literals in cost tool (8) | AC-5 | bound read from the header; waiver one named constant with date and decision |
| 4 | Pattern growth (9) | AC-5 | patch index in padding (asserted) or reported vs NPIQ_RAM_PROJECT + check_store_map |
| 5 | No failure counters (10) | Task 1 | fm_late, fm_refused, fm_offs_forced, render-written volatile |
| 6 | Mutants for the new state | Task 2, verification | owner mask, stop release, carry counter added; mutate_fm 26/26 with NPIQ_HOT markers |

### Deferred (Can Safely Defer)

| # | Finding | Rationale for Deferral |
|---|---------|----------------------|
| 1 | RICOCHET rise on FM bounces | needs the PITCH screen's semantics; bounces still retrigger, recorded |
| 2 | Per-step gate length and per-step patch locks | sequencer format change; one-step gate is defined and tested |
| 3 | Real-cycle check of the FM path | only possible at M0 (×2 calibration), already a deferred issue |

## 5. Audit & Compliance Readiness

- Evidence: goldens (old unchanged, new fm_beat on gcc and clang), make cost output with the waiver, ramcode
  report, RT report and mutation results all go to 04-03-EVIDENCE.md.
- Silent failures: carry-over, refusals and forced offs are now counted and readable.
- Reconstruction: event order and ownership are defined, so a recorded event list replays to the same audio.
- Ownership: every line or RAM decision is Carlos's at the checkpoint; the waiver names him and the date.

## 6. Final Release Bar

- Must be true: old goldens byte-identical without regeneration; no hung note after stop/panic; same-sample order
  and ownership tested; FM cost printed with the waiver and nothing else over its line; RAM code fits or the
  decision is Carlos's.
- Remaining risk if shipped: the FM path is over its CPU line until M0 (accepted 2026-12-18); RAM code may need a
  line move.
- I would sign this with the upgrades applied.

---

**Summary:** Applied 4 must-have + 6 strongly-recommended upgrades. Deferred 3 items.
**Plan status:** Updated and ready for APPLY

---
*Audit performed by PAUL Enterprise Audit Workflow*
*Audit template version: 1.0*
