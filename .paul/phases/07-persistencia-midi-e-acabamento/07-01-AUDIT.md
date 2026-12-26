# Enterprise Plan Audit Report

**Plan:** .paul/phases/07-persistencia-midi-e-acabamento/07-01-PLAN.md
**Audited:** 2026-12-26
**Verdict:** conditionally acceptable → acceptable with the upgrades below applied

---

## 1. Executive Verdict

Conditionally acceptable. The layering is right (SCENE math on the UI side, two zeroed bytes in core, goldens held),
but the plan left four behaviours open that decide what Carlos hears and touches: whether held notes follow a cents
change, what a knob shows and edits at an intermediate morph, whether other PITCH paths wipe the cents, and how the
applied DRAG meets the ±half-step rule. It also ignored that two budgets have almost no room (KIT + SEQ 0.4 cycles,
RAM code 104 B). With the upgrades applied I would approve it.

## 2. What Is Solid

- Mute through npiq_mix_gains: reuses the existing ramp and the word-wise signal compare; zero means the old sound.
- Cents and mute in former pad bytes with size asserts: no struct grows, every golden can stay byte-identical.
- npiq_scene_apply outside the audio path, writing the pattern that the existing handover carries: no new
  UI → audio word, no new RT surface beyond two reads.
- Prediction before code, RT review gate between tasks, mutants for the new file.
- Out-of-scope list (save, CC, legends) keeps 07-02/07-03 owning their parts while the layout is fixed here.

## 3. Enterprise Gaps Identified

1. Budget headroom: KIT + SEQ 3 062.6 of 3 063, FM_GLUE_MAX / CLOUD_GLUE_MAX tight, .app_ram 104 B free. The cents add
   and the mute select land on hot paths; nothing said what happens if a line is crossed.
2. Held notes vs cents left as "whatever the prediction says": a morph over held CLOUD pads would do nothing audible.
3. Edit semantics at intermediate morph undefined: the knob would move the live value by a fraction of a detent and
   show a number that is neither SCENE's.
4. Other PITCH paths rebuild the pitch block (first-turn copy, SEL + LFO, factory resets): cents could be silently
   zeroed.
5. DRAG lerp vs the app's ±half-step clamp, which depends on div: a SCENE taken at 1/8 and applied at 1/32 could
   exceed it.
6. REC held + OP1–OP4 in STEPS collides with OP1–OP4 picking the TRACK and with REC's tap-to-arm.
7. A pick or a large morph step mid-play could drop or double a note (DRAG jump) — no check.
8. Muted TRACK not visible on its LANE (HANDOFF 5.5.3 dotted ring exists, unused for mute).
9. HOME's meaning changes on the STAGE only; other screens must keep "HOME = STAGE page 1".
10. No round-trip / idempotence property for take/apply (07-02 will rely on it).

## 4. Upgrades Applied to Plan

### Must-Have (Release-Blocking)

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| M1 | Budget/RAM headroom unguarded | AC-7, Task 1, verification | Stop-and-report rule for every cost line and the 104 B RAM code room |
| M2 | Held notes vs cents undefined | AC-3, Task 1 | Held FM/CLOUD notes follow at the next control tick; stop if the path is note-on only |
| M3 | Edit semantics at intermediate morph | AC-5, Task 2 | Nearest SCENE gets exactly the detents; digits show its value; pattern = clamped lerp; tested at 30/80 |
| M4 | Cents wiped by other PITCH paths | AC-3, Task 2 | First-turn copy, SEL + LFO, factory resets keep cents; tested |
| M5 | DRAG vs ±half step per div | AC-5, Task 2 | App clamp after apply; div/length change re-applies |
| M6 | REC + OP collisions in STEPS | AC-5, Task 2 | No focus change, no step toggle, no arm; REC + OP5/6 nothing |

### Strongly Recommended

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| S1 | Notes dropped/doubled on picks | AC-6, Task 2 | Onset count per TRACK per bar vs the unmorphed beat |
| S2 | Mute invisible on the LANE | AC-5, Task 2 | Muted LANE points as UI_DOT_MUTE; new UI scene |
| S4 | No round-trip property | AC-4, Task 1 | Idempotence and take(apply(A, A, m)) == A |
| S5 | HOME regression risk | AC-5, Task 2 | HOME elsewhere opens STAGE page 1; app tests |

### Deferred (Can Safely Defer)

| # | Finding | Rationale for Deferral |
|---|---------|----------------------|
| D1 | Instant jumps on a pick (up to 100 cents, DRAG at the next hit) | Ear question; the checkpoint listens; a glide is a later plan if Carlos asks |
| D2 | No SCENE pick in KEYS (OP5/OP6 play notes) | HANDOFF 5.5.5 defines the pick in STEPS; the morph knob works in both modes |
| D3 | Version byte only reserved | Format and versioning are 07-02's scope |
| D4 | CC for morph and mutes | 07-03's scope (HANDOFF 5.5.6) |

## 5. Audit & Compliance Readiness

Evidence: the prediction is committed before code, the goldens are byte compares, RT verdict and mutant totals are
stated in EVIDENCE. Silent failure points were the budgets and the cents being wiped by another path — both now
have explicit tests or stop rules. Ownership: budget moves are Carlos's only, restated in AC-7.

## 6. Final Release Bar

Must be true: every existing golden byte-identical; AC-1..AC-8 with the audit clauses pass; no cost or RAM line
crossed without Carlos; checkpoint approved by ear and eye. Remaining risk: instant jumps on picks (D1), cost of the
cents add on the device (M0). Signed off with the upgrades applied.

---

**Summary:** Applied 6 must-have + 4 strongly-recommended upgrades. Deferred 4 items.
**Plan status:** Updated and ready for APPLY

---
*Audit performed by PAUL Enterprise Audit Workflow*
*Audit template version: 1.0*
