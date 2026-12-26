# Enterprise Plan Audit Report

**Plan:** .paul/phases/07-persistencia-midi-e-acabamento/07-03-PLAN.md
**Audited:** 2026-12-26
**Verdict:** conditionally acceptable → ready once the upgrades below are in (applied)

---

## 1. Executive Verdict

The draft was conditionally acceptable. It placed the stamp correctly: in the render, with the frame exact, and
the tap app-owned so the engine grows by one pointer. It also proved AC-20 with an injected clock rather than with
the simulator's wall clock. Four gaps would each have failed in normal studio use, and I would not sign it without
them closed:
- the frame-to-time mapping carried the render's call-start jitter straight into the MIDI;
- the tick could read an entry before its due time was written;
- note offs could be lost to a full ring;
- the same pitch twice on one channel was undefined.

With the upgrades applied, it is approved.

## 2. What Is Solid

- **The stamp is the render's own** (AC-1): the MIDI cannot disagree with the audio by construction.
- **The tap is owned by the app and is off by default.** The engine costs 4 B, which is inside its 12 B margin,
  and core/ gets no plat.h.
- **Notes go out through `plat_midi_rt` from the 10 kHz tick.** This is the only platform path that does not
  quantize to the block or to the 2 kHz poll.
- **The STOP rule on every budget line** is kept, as in 07-01 and 07-02.
- **Program Change reuses 07-02's `load_ask`**, so there are no new flash paths and no new refusal rules.

## 3. Enterprise Gaps Identified

1. A due time computed as call start + offset carries the start jitter (up to one block, 5.8 ms) into every note.
   AC-2's "within 1 ms" could not pass.
2. The core publishes its write index before the app's post-pass writes the due ticks. A tick nested in the render
   between the two would read garbage due times.
3. When the ring is full, note offs are dropped like note ons, so notes hang in the DAW.
4. Two overlapping ons of one pitch on one channel (RICOCHET, JITTER, live over sequenced): the off/on pairing was
   undefined. MIDI has one state per channel and note.
5. With no listener or across a replug, the ring fills or the owed set goes stale.
6. Input: BLE, SysEx and other CIN packets come through `plat_midi_in`. The drain bound and a CC flood were
   unspecified.
7. A MIDI-in note off can be refused by a full live queue. This is 07-02's RT-03, now reachable from outside, and
   leaves a live note hanging.
8. Clock pulses were computed from `bpm100` on their own time base. They could drift from the notes at a tempo
   change, and PLAY/FA ordering and SPP were unspecified.
9. `next_id` would cross bit 31 (the MIDI-in mark) after 2^31 notes.
10. The simulator's `plat_ticks24` is wall time, so midi.txt must not assert any timing.

## 4. Upgrades Applied to Plan

### Must-Have (Release-Blocking)

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| M1 | Call-start jitter into the due time (gap 1) | AC-2b, Task 1 step 5 | A linear time line (anchor, 544 ticks a frame). It re-locks only past 2 ms or at PLAY, and re-locks are counted. |
| M2 | Tick reads an entry before its due time (gap 2) | AC-2b, Task 1 step 5 | Core index is staging only. The app's pass writes the due ticks, then publishes the index (barrier). Tested with a tick between every store. |
| M3 | Offs lost on overflow (gap 3) | AC-2c, Task 1 step 6 | The ring reserves one slot per owed off. A full ring drops only ons, and their offs with them. Both are counted. |
| M4 | Same pitch twice (gap 4) | AC-2c, Task 1 step 6 | Off before on at the same instant. Orphan offs are dropped and counted. |
| M5 | No listener, replug (gap 5) | AC-9, Task 2 step 8 | Discard while nobody listens. The owed set clears on a link change. |
| M6 | Input ports, drain bound (gap 6) | AC-9, Task 2 step 8 | USB and TRS only. BLE is counted. SysEx goes to app_sysex. N messages a frame. |
| M7 | MIDI-in off refused by a full live queue (gap 7) | AC-9, Task 2 step 8 | A pending list, retried each frame, never dropped. |

### Strongly Recommended

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| S1 | Clock on its own time base (gap 8) | Task 1 step 7, Scope | Pulses are stamped by the render from the sequencer's tick. F8 only while playing; FA first, FC last. No SPP or Continue. |
| S2 | `next_id` into bit 31 (gap 9) | Task 1 step 6 | It wraps within 31 bits. |
| S3 | Host timing nondeterministic (gap 10) | Task 2 step 9 | midi.txt checks order, counts and contents only. Timing is checked in test_midi. |
| S4 | CC flood | Task 2 step 8 | Coalesced per frame, last value wins. |
| S5 | Traceability | Task 1 step 8 | EVIDENCE maps each AC to a test and its numbers. |

### Deferred (Can Safely Defer)

| # | Finding | Rationale for Deferral |
|---|---------|----------------------|
| D1 | Song Position Pointer and Continue | PLAY always starts at step 0, so FA is exact. SPP is needed only with song mode, which is out of scope for 1.0. |
| D2 | L's final value | Only the device's audio delay sets it; it is [M0]. A constant does not affect AC-20, which measures relative timing. |
| D3 | MIDI out over BLE or to a USB-host device | Out of scope for 1.0 (HANDOFF §6). |

## 5. Audit & Compliance Readiness

- **Evidence:** test_midi_tap and test_midi give per-AC numbers (out − render: maximum and spread). Every drop,
  re-lock and refusal is counted and exposed as an expect. EVIDENCE maps AC → test → numbers.
- **Silent failures:** none remain. Every overflow, ignored port and orphan off is counted.
- **Reconstruction:** midi_out.txt from midi.txt is kept for the checkpoint.
- **Ownership:**
  - one writer per index (render: staging; app pass: published; tick: read);
  - main loop only for input and CC out.

## 6. Final Release Bar

- **Must be true before it ships:**
  - AC-1 to AC-9 pass on the host;
  - the RT review (render tap, post-pass, tick) is approved;
  - the tick's worst case is stated;
  - no budget line moves without Carlos.
- **Risks that remain:**
  - the USB 1 ms frame and the Mac's scheduling, which only M0 measures (AC-20 [M0]);
  - L's value;
  - the CPU cost of the stamp against KIT + SEQ at 3 062.7 of 3 063. This is covered by the STOP rule.
- **Sign-off:** I would sign this with the upgrades applied.

---

**Summary:** Applied 7 must-have + 5 strongly-recommended upgrades. Deferred 3 items.
**Plan status:** Updated and ready for APPLY

---
*Audit performed by PAUL Enterprise Audit Workflow*
*Audit template version: 1.0*
