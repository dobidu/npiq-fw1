# Enterprise Plan Audit Report

**Plan:** .paul/phases/05-desvio-de-sinal/05-05-PLAN.md
**Audited:** 2026-12-21T15:30:00-03:00
**Verdict:** conditionally acceptable → ready after the upgrades below

---

## 1. Executive Verdict

Conditionally acceptable. The screen design, the no-sound-change rule and the RAM-code discipline are sound. Four
gaps would have shipped real defects:
- the decimation phase relied on a frame counter the engine does not have;
- the UI's ring copy could keep a torn window;
- FX + white key 1 in STEPS would also have toggled step 1;
- the tap would have cost cycles on every chunk on a render already over its line, even with nobody looking.

All four are fixed in the plan. With them applied I would approve it.

## 2. What Is Solid

- **Audio untouched by construction.** The tap only writes outside the audio path. Identity is tested with and
  without a scope, at every block size, and every golden is named.
- **RAM code discipline.** Only a test and two NPIQ_FAR calls go in bus_chunk; the copy code is XIP. The
  ram_code_allow change is explicit and goes to the checkpoint.
- **One edit path.** Edits go through the existing `want` queue, the handover and the pattern's own clamping
  setters. There is no new path into the render.
- **Old screens protected.** The 18 old scenes stay unchanged. The band loop is not touched, and bands_max ≤ 2 is
  asserted.
- **Scope kept narrow.** The wear visual, CLEAN SCREEN and the luminance checker are left to 05-06, with no partial
  work here.

## 3. Enterprise Gaps Identified

1. The engine has no running frame count. "Phase counted from the render's first frame" was unimplementable as
   written, and a per-chunk phase would differ between block splits.
2. The render is an ISR on one core, and the UI copy can be preempted mid-copy. If more than one chunk lands during
   the copy, entries inside the 192 window are overwritten. "Torn edge accepted" was wrong: the tear is not at the
   edge.
3. White key 1 is a step key in STEPS. FX + key 1 would have fired the hit and also toggled the step. Releasing FX
   after a hold also needed a rule.
4. The tap ran every chunk once attached. The worst-case render is already 7 939.5 against 4 496 (05-04), so the tap
   would cost cycles that buy nothing when SIGNAL is closed.
5. The wow/flutter stage delays the signal by NPIQ_WEAR_WOW_D0 = 48 frames. Where it enters, worn − clean is mostly
   delay, a large jump in the residual. This was not stated.
6. Lowest-dirty-first band loop plus live marks every frame: bands 0 and 5 could be starved on SIGNAL.
7. The ALGORITHM meaning changes from a placeholder to the master WEAR. Any old sim script that turns ALGORITHM
   without SEL and compares audio with core/'s render could fail silently or be "fixed" by loosening it.
8. The 12 echo sync note values had no strings and no ruler rule.
9. There was no stop rule if .app_ram passes 45 056 with 184 B left.
10. The float → int16 conversion could pull in a libgcc helper.

## 4. Upgrades Applied to Plan

### Must-Have (Release-Blocking)

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| M1 | No frame counter for the decimation phase | AC-1, Task 1, verification | Carried scope_ph word (0..DECIM−1), advanced per chunk; tests at splits 1 and 7; "phase not carried" mutant |
| M2 | Torn ring copy | AC-4, Task 2, Task 3, verification | live_scope_copy (pure, host-tested) keeps a copy only if scope_n moved ≤ 64 entries during it; else drop and count scope_torn |
| M3 | FX + key 1 toggles a step in STEPS | AC-4, Task 2, files_modified (steps.{h,c}), verification | FX held passed to steps_keys like rec_held; no step, lock or page change; release after a hold does nothing |
| M4 | Tap runs with nobody looking | AC-1, Task 1, Task 2, verification | scope_on volatile word; tap only while SIGNAL page 1 is shown; off = no FAR call; test and mutant |

### Strongly Recommended

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| S1 | Wow delay dominates the residual | AC-2, Task 3, checkpoint | Residual RMS against WEAR macro 0..100 in EVIDENCE; the checkpoint decides alignment |
| S2 | Bands 0 and 5 starved | AC-4, Task 2, verification | Live marks only when bands 1–3 are clean; tested latency for band 5 |
| S3 | ALGORITHM meaning change against old audio scripts | AC-4, Task 2, Task 3, verification | The affected scripts are listed; audio comparisons must still pass |
| S4 | Echo sync ruler unspecified | AC-4, Task 2 | The 12 note values from fx.h as strings; ruler ends and seam tested |
| S5 | No .app_ram overflow rule | AC-1 | Stop at the checkpoint; nothing moves without Carlos; app .bss before and after printed |
| S6 | float → int16 helper | AC-1 | Reuse the echo line's saturating helper; check_core_symbols passes |

### Deferred (Can Safely Defer)

| # | Finding | Rationale for Deferral |
|---|---------|----------------------|
| D1 | Residual in the focus TRACK's colour while it is master data | A visual choice, not a defect; asked at the checkpoint (item 6) |
| D2 | Point decimation instead of min/max per column (a transient between picks is missed) | Display only, and 4× decimation at 17 ms is legible; revisit if Carlos finds it unreadable |
| D3 | LAYER legend for the FX LAYER | ROADMAP puts every LAYER legend in phase 7 (AC-17); the LED is lit now |

## 5. Audit & Compliance Readiness

- **Evidence:** EVIDENCE records goldens, sizes, cost, the RT review, the residual RMS table and the ALGORITHM script
  list. The new scenes are hashed goldens.
- **Silent failures:** torn copies, scope state and hits are counted and exposed as expect keys; attach errors are
  returned. There are no silent drops.
- **Reconstruction:** the mutant scripts cover each new rule, and the scenes are reproducible from fixed data.
- **Ownership:** budget lines, ram_code_allow and the visual choices go to Carlos at the checkpoint. Nothing is
  installed on the FM-1.

## 6. Final Release Bar

- **Before it ships:** all of the following must hold.
  - the audio goldens are bit for bit, with and without the scope;
  - the 18 old scenes are unchanged;
  - .app_ram ≤ 45 056;
  - the M1–M4 tests pass;
  - the checkpoint is answered.
- **Risks remaining:**
  - XIP fetch cost of the tap on the device is unknown until M0. It is small, and off unless SIGNAL is shown.
  - The residual where wow enters may read as noise, pending decision S1.
- **Sign-off:** I would sign it with the upgrades applied.

---

**Summary:** Applied 4 must-have + 6 strongly-recommended upgrades. Deferred 3 items.
**Plan status:** Updated and ready for APPLY

---
*Audit performed by PAUL Enterprise Audit Workflow*
*Audit template version: 1.0*
