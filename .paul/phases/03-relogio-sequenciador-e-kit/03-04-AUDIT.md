# Enterprise Plan Audit Report

**Plan:** .paul/phases/03-relogio-sequenciador-e-kit/03-04-PLAN.md
**Audited:** 2026-12-13T02:00:00-03:00
**Verdict:** conditionally acceptable → ready after the upgrades below

---

## 1. Executive Verdict

**Conditionally acceptable.** I would not have approved the plan as first written. It had two defects that
would have produced wrong behaviour, and its tests would not have caught either one:

1. **Hold and tap collide.** A white key toggled its step on press, and holding the same key is the lock
   gesture. So every lock gesture would also toggle the step, and writing a lock on a step that is on would turn
   it off.
2. **The lock reach was wrong.** The lock was to be clamped to ±½ step on its own. The sequencer clamps
   DRAG + lock together (`core/seq/seq.c` `dev_of`). With DRAG +15 ms, the last 15 ms of the knob's travel would
   have moved nothing. That is the "knob without visible effect" defect HANDOFF 5.5.7 forbids.

A third issue made the proof empty. The simulator check read `kit_dev0` (the kick's word) for a snare lock, and
expected the lock alone (662 samples) when the sound carries DRAG + lock.

With the upgrades applied, I would approve it.

## 2. What Is Solid

- **`core/` untouched, with a stop rule.** All writes go through the existing handover, so the render path and
  its RT review from 03-03 stay valid. The rule that stops the task before any `core/` change closes the 03-03
  skill gap at its source.
- **A pure STEPS model with a bounded queue.** It is testable on the host with no platform. The queue refuses
  and counts instead of overwriting, so a lost edit is observable.
- **Red is defined as a pixel test** with the reference PNGs held. AC-23 becomes measurable, not just a
  convention.
- **Scope cut is explicit.** KEYS, TIME, real-time recording, SCENES, undo and LAYER legends are each assigned
  to a later plan, so they do not leak in.

## 3. Enterprise Gaps Identified

1. Press-to-toggle collides with hold-to-lock: there is no way to lock without toggling.
2. Several keys held, and focus/page/mode/instrument changes during a hold, were unspecified. The lock target
   was ambiguous.
3. The lock clamp ignored the DRAG + lock sum, leaving dead travel. The value shown could differ from the sound
   after a div or BPM change.
4. AC-4's proof checked the wrong word (`kit_dev0`) with the wrong value (the lock alone). "Only that step moves"
   was never actually tested on audio.
5. Red would show while holding an off step, where no lock can be written. That is red without a lock. REC held
   (erase) also risked lighting the record pictogram.
6. A step toggled off kept its lock, silently using one of the TRACK's 16 slots. The 17th-lock refusal could
   then appear with no visible locks on screen.
7. The LEDs and LANE read only `view()`, so queued presses would not show while PENDING/STALE.
8. On the KIT a lock moves every instrument on the step. The plan did not say so, and a user would expect a
   per-instrument lock.
9. The order of several key edges in one frame was undefined, which made tests nondeterministic.
10. REC's own tap was undefined in 03-04, a collision risk with 03-05's recording.

## 4. Upgrades Applied to Plan

### Must-Have (Release-Blocking)

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | Hold/tap collision | AC-2, Task 1, decisions D-hold | Toggle at release, only if no encoder turned during the hold; mutation "toggle at key-down" |
| 2 | Lock reach vs `dev_of`'s sum clamp | AC-4, Task 1 | Lock clamped to [−half − drag, half − drag] (KIT: TRACK + focus instrument DRAG); mutation "clamp on the lock alone" |
| 3 | AC-4 proof on the wrong word and value | AC-4, Task 1, Task 2, verification | Host audio test: every hit unchanged except the locked step's (DRAG + lock ± 1 sample); simulator `kit_dev1` = 1 323 ± 1 |
| 4 | Red without a lock (off step, REC held) | AC-5, Task 2, Task 3 | Red only when the held step is on; REC held shows no red; shots `heldoff.png`; mutation |

### Strongly Recommended

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | Hold target and cancellation undefined | AC-2, Task 1 | First held key only; hold ends with no toggle on focus/page/mode/instrument change; tests |
| 2 | Off steps keep locks | AC-2, Task 1, D-lockoff | A step going fully off clears its time lock; mutation |
| 3 | LEDs/LANE lag queued edits | AC-3, Task 1 | `steps_preview` = view + queue; property test equal to `steps_apply` over 1 000 random sequences |
| 4 | Shown lock vs applied lock after div/BPM/DRAG change | AC-4, Task 1 | KNOB 1 shows the effective lock (`steps_effective_lock10`) |
| 5 | KIT lock scope | AC-4 | Stated: a lock is per step, every instrument on it moves; all its dots move |
| 6 | Edge order in a frame; REC tap | AC-1, AC-2, Task 1, Task 2 | Releases then presses, in key order; REC alone does nothing in 03-04 (tested) |

### Deferred (Can Safely Defer)

| # | Finding | Rationale for Deferral |
|---|---------|----------------------|
| 1 | The entered pattern is lost at power-off | Save/load is phase 7 by plan. Nothing on the device before M0, so no user loses work |
| 2 | fm1-base may reserve key or button combinations (update or recovery) that STEPS could shadow | Matters only on the device; 03-06 [M0] checks it against the platform's docs before install |
| 3 | Breathing LEDs and LAYER legends (AC-17) | Phase 7 by scope; the 3 static levels meet HANDOFF's "nothing blinks fast" |
| 4 | Velocity per step not editable | A knob without a visible effect is a defect; comes with KEYS recording (03-05) |

## 5. Audit & Compliance Readiness

- **Evidence:**
  - every acceptance criterion now has a host test or a simulator expectation, and mutations for each new rule;
  - the AC-4 audio proof makes "only that step moves" reconstructible from test output.
- **Silent failures:**
  - queue overflow is refused and counted (`refused`);
  - the 17th lock is refused and shown ("full");
  - freed lock slots on step-off remove the hidden way to reach the 17th.
- **Ownership:** Carlos's decisions are recorded with dates (D-split, D-rec). Mine are marked (D-boot, D-inst,
  D-knobs, D-led, D-hold, D-lockoff) for his review at the checkpoint.

## 6. Final Release Bar

- **Must be true before it ships:**
  - toggle at release;
  - the effective lock clamp;
  - the audio proof;
  - red only with a lockable held step;
  - `core/` unchanged;
  - goldens and PNGs held;
  - Carlos approves the demo.
- **Remaining risks:**
  - LED level legibility (mid vs dim) is unproven until the device (03-06);
  - the boot-in-STEPS and SEL + ALGORITHM instrument choices are mine and may change at the checkpoint.
- **Sign-off:** I would sign this plan with the upgrades applied.

---

**Summary:** Applied 4 must-have + 6 strongly-recommended upgrades. Deferred 4 items.
**Plan status:** Updated and ready for APPLY

---
*Audit performed by PAUL Enterprise Audit Workflow*
*Audit template version: 1.0*
