# Enterprise Plan Audit Report

**Plan:** .paul/phases/04-fm-cloud-e-desvio-de-tom/04-07-PLAN.md
**Audited:** 2026-12-19
**Verdict:** conditionally acceptable → ready after the upgrades below (applied)

---

## 1. Executive Verdict

Conditionally acceptable. The design is sound: the PITCH DEVIATION lives in the pattern next to TIME's, the default
reproduces the patch exactly, and every old golden is protected. Before the upgrades, though, the plan did not
define three things the render depends on:
- **When the engine applies the block:** "when it changed" had no mechanism and no bound.
- **How far a rise can go:** up to ±19 200 cents, past every tested and audited pitch.
- **What a setting change does to a sounding note:** TUNING and the pmod settings behave differently, and the plan
  said only "keep their pitch".

I would not have signed it as written. With the upgrades applied, I would.

## 2. What Is Solid

- **Old goldens stay valid.** `own = 0` is the default and the demo beat's, so every existing golden is a regression
  check for free.
- **The rise already exists.** The sequencer computes it (`e->cents`). The plan only carries it in the existing
  8-byte event, so no new event type and no change to the event size.
- **Edits stay out of the render.** Clamping happens on the UI side, and the block applies at the call's start, at
  most once a call. This is the same discipline as `set_patch` (RT-02 of 04-02 and 04-04).
- **The scope is fenced.** MTS (04-09), SOUND (04-08), user tables and `budget.h` are explicitly out.
- **The screens follow TIME's.** The LENS, the over-range mark and the page structure are the ones TIME already
  uses, so the UI rules carry over.

## 3. Enterprise Gaps Identified

1. **Change detection undefined.** "When the block changed (handover)" misses a patch change while `own = 1`. It also
   gives no bound and no proof that an unchanged block costs nothing.
2. **Worst case of a call's start not stated.** A patch change and a pitch apply can land in the same call, plus
   the per-call compare. Neither was in the cost model.
3. **Rise unbounded in pitch.** 16 bounces × 1 200 cents takes a note far past MIDI 127. `npiq_pitch_inc` clamps at
   0.45 Fs, but the pitch lands outside the range that was tested and audited for aliasing.
4. **Mono-legato bounce undefined.** On a mono patch, does a bounce glide or jump?
5. **Sounding-note semantics ambiguous.** `npiq_pmod_set` acts at once; a TUNING change can only act at the next
   note. The plan said only "keep their pitch".
6. **Torn reads in the UI.** Band 2 and band 3 come from two different words. Band 4 needed a source.
7. **No way back to the patch's pitch.** `own = 0` was reachable only in tests.
8. **KIT and TAPE blocks unspecified.** Nothing said that values in them are inert.
9. **The CLOUD's new call is placement-sensitive.** The pool runs from XIP (04-06), so its new `set_pitch` needs the
   far-call rule.
10. **Edit path unspecified.** Would pitch edits go through the STEPS op queue, or the STAGE knob path?
11. **Pattern growth not stated.** It affects the tests that read `sizeof`, the FLASH-MAP estimate and
    `check_store_map`.

## 4. Upgrades Applied to Plan

### Must-Have (Release-Blocking)

| # | Finding | Plan Section Modified | Change Applied |
|---|---|---|---|
| 1 | Change detection (gaps 1, 8) | AC-1, Task 1 | Applied copy per TRACK, compared at call start; applied on a difference or a patch change, at most once a call; apply counter proves 0 applies when unchanged; KIT and TAPE blocks inert (test) |
| 2 | Worst case of a call's start (gap 2) | AC-6, verification | Patch change + pitch apply in the same call + the compare counted in `make cost` |
| 3 | Rise bounds and mono bounce (gaps 3, 4) | AC-2, Task 1 | Whole pitch clamped to MIDI 0..127 before `npiq_pitch_inc`; mono-legato bounce = legato note (tests) |

### Strongly Recommended

| # | Finding | Plan Section Modified | Change Applied |
|---|---|---|---|
| 1 | Sounding-note semantics (gap 5) | AC-1 | TUNING at the next note; pmod settings at once, as `set_patch` does; both tested |
| 2 | Torn reads, band 4's source (gap 6) | AC-3 | Band 2 from one word; DRIFT may be one call apart, documented; band 4 derived by the UI |
| 3 | Return to the patch (gap 7) | AC-4, Task 3 | Knob columns show the patch's values marked "patch" while `own = 0`; SEL + LFO = `own = 0` |
| 4 | CLOUD in XIP (gap 9) | Task 1, verification | `npiq_cloud_set_pitch` through `NPIQ_CLOUD_FAR`; `make app-device` ramcode ok, RAM code stated |
| 5 | Edit path (gap 10) | Task 3 | Through `knob()` and the handover, as DRAG; not the STEPS queue; app script checks an edit during play |
| 6 | Pattern growth (gap 11) | Task 1 | `sizeof` before and after in EVIDENCE, `FLASH-MAP` estimate, `check_store_map` |

### Deferred (Can Safely Defer)

| # | Finding | Rationale for Deferral |
|---|---|---|
| 1 | Editing the 12 offsets of user TUNINGs | Scope limit agreed: the tables stay 12-TET until a later plan; the screen shows whatever table is chosen |
| 2 | Pitch words to MIDI out | Phase 7 (MIDI OUT with microtiming); the words are UI-only now |
| 3 | Aliasing at the clamped extremes (note 127 + DRIFT / vibrato) | The 04-09 closing audit covers it, with everything on in the engine; 04-07 adds no waveform |

## 5. Audit & Compliance Readiness

**Evidence.** After the upgrades, the plan produces:
- an apply counter;
- per-TRACK isolation tests;
- clamp tests;
- an unchanged-golden list;
- a new golden under the refusal rule;
- mutation scripts;
- the RT review;
- RAM code and `sizeof` figures.

**Silent failures.** These are now prevented:
- a stale applied block (counter and compare);
- a pitch out of range (clamp and test);
- a KIT or TAPE block leaking into the sound (test);
- an XIP call that does not reach (ramcode check).

**Remaining weak point.** The screen-word skew is documented rather than eliminated. That is acceptable: it is
display only and lasts at most one frame.

## 6. Final Release Bar

What must be true before this ships:
- all earlier goldens unchanged;
- apply counter at 0 with an unchanged block;
- rise clamped;
- the worst-case call start counted;
- the CLOUD still in XIP with ramcode ok;
- the checkpoint heard and seen by Carlos.

Risks that remain:
- The CPU lines are still over and are decided at M0. This plan adds a little to the FM and CLOUD code figures.
- The PITCH screen's legibility at the real panel's size is unverified until M0.

I would sign it with these upgrades.

---

**Summary:** Applied 3 must-have + 6 strongly-recommended upgrades. Deferred 3 items.
**Plan status:** Updated and ready for APPLY

---
*Audit performed by PAUL Enterprise Audit Workflow*
*Audit template version: 1.0*
