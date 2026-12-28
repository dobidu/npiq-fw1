# Enterprise Plan Audit Report

**Plan:** .paul/phases/07-persistencia-midi-e-acabamento/07-07-PLAN.md
**Audited:** 2026-12-28
**Verdict:** conditionally acceptable → ready for APPLY. The upgrades below are applied to the plan.

---

## 1. Executive Verdict

The plan is conditionally acceptable. Its scope is small and app-only:

- core/, platform/ and the goldens do not change;
- the plan reuses a proven pattern, 07-03's `mid.off_wait`.

As written, AC-1 and AC-2 could not be tested. Three upgrades fix that; with them, I would sign it.

## 2. What Is Solid

- The key-up release in core is by note: `route_chunk` keeps the `live_own` bit per note. A retried key-up with a
  fresh id therefore releases the right voice, with no core change.
- The rule that a key-up records no stamp (`engine.c` ~573) means a retry adds nothing to the stamp queue.
- D1 reuses the TUNINGs failure path (`slot_say(sv.slot, UI_S_FAIL)`). No string is added.
- `fm_held` and `cloud_held` probes already exist, so AC-1 can check that no voice is left holding a note.

## 3. Enterprise Gaps Identified

1. `midi_qblock` gates only `MIDI_PUSH`. The KEYS pushes call `npiq_note_push` directly, so the script cannot refuse
   them.
2. The retry's place in the frame was not stated. If it lived inside the MIDI frame, a skipped MIDI frame would skip
   it. If it ran after `keys_press`, a new note-on could land before the old key-up.
3. No probe reads the knob band's word. D1's "says fail" had no expect.
4. A track outside FM and CLOUD would index `up_wait` out of range.
5. The .bss line was stated as a symbol delta. The 07-06 precedent shows the span is what grows.
6. The retrigger clear was not tied to the note-on being accepted.
7. The RT agent needed the note-based release as context to judge the fresh id.

## 4. Upgrades Applied to Plan

### Must-Have (Release-Blocking)

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| M1 | qblock does not gate KEYS | Task 1 action | `MIDI_PUSH` → `LIVE_PUSH`, which gates every panel push; midi.txt passes unchanged |
| M2 | Retry placement | Task 1 action | Runs every frame at the head of the KEYS/STEPS block, before `keys_press`, outside `midi_in_frame` |
| M3 | No probe for the shown word | Task 1 action and tests | New `edit_unit` probe; D1 expects `save_rc -5` and FAIL's index |

### Strongly Recommended

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| S1 | Track bound | Task 1 action | A key-up off FM or CLOUD is pushed plainly and never indexes `up_wait` |
| S2 | .bss measure | Task 1 verify | Span delta ≤ 32 B is the plan's line; above it, STOP to Carlos |
| S3 | Retrigger clear | Task 1 action | The bit is cleared only when the note-on is accepted |
| S5 | RT brief context | Task 2 action | The note-based release is given as a fact, not as a conclusion |

### Deferred (Can Safely Defer)

| # | Finding | Rationale for Deferral |
|---|---------|----------------------|
| D1 | A note-on refused by a full queue is still dropped (`notes_full`) | By design since 03-05: a lost note-on hangs nothing |
| D2 | The queue's real fill under pressure on the device | [M0] |

## 5. Audit & Compliance Readiness

- Evidence: EVIDENCE holds the RT-xx report, the mutation results, the size deltas and the AC table.
- Silent failure: D1 closes the last silent flash failure.
- Ownership: budget lines stay with Carlos, through the STOP rule.

## 6. Final Release Bar

The plan is ready once:

- the keysup.txt cases pass;
- `mutate_close7` catches every mutant;
- the RT verdict is "approved" or "approved with S3";
- core/ and platform/ have no diff.

I would sign it with M1–M3 in.

---

**Summary:** 3 must-have and 4 strongly recommended upgrades are applied; 2 items are deferred.
**Plan status:** Updated and ready for APPLY.

---
*Audit performed by PAUL Enterprise Audit Workflow*
*Audit template version: 1.0*
