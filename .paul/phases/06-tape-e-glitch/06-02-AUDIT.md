# Enterprise Plan Audit Report

**Plan:** .paul/phases/06-tape-e-glitch/06-02-PLAN.md
**Audited:** 2026-12-24
**Verdict:** conditionally acceptable (acceptable after the upgrades below, which are applied to the plan)

---

## 1. Executive Verdict

Conditionally acceptable. The plan's shape is right: it consumes events the sequencer already makes, it reuses the
06-01 crossfade, it keeps the engine's size, and it predicts the goldens before writing code. But four of its
mechanisms do not hold against the code as it is:

- the event's sample (`offset >> 1`) is wrong on odd-frame chunks and breaks block independence;
- the "restart from the current mix" during a crossfade does not exist, because 06-01 has one old head;
- an in-place slice at 100 % while dubbing reads the write zone and is silent to its end;
- the quiet early return would let skips go uncounted.

It also states two app behaviours that the app does not have. Real-time slice recording is gated by an arm that a REC
tap on TAPE never sets. And the boot pattern's TRACK 4 steps would chop every recording made in the app.

As written, I would not sign it. With the upgrades below applied, I would.

## 2. What Is Solid

- **No change to seq.c.** TRACK 4's events already exist (`npiq_event`, offsets per chunk, bounces with a decayed vel).
  JITTER, chance and drop are stateless hashes of (seed, track, step, loop), so clearing TRACK 4's steps in
  `npiq_pattern_tape_demo` cannot move another TRACK's timing. The tape_beat prediction is sound.
- **The slice state lives in `npiq_tape`** (the app's .bss), not in `npiq_engine`. The engine has 44 B of margin.
- **Slice start `(k·len) >> 3` in uint32.** It has no table and no division. `len ≤ 131 072`, so `8·len < 2^20` holds
  for the reversed end too.
- **The golden prediction is committed before code**, with a stop rule. There is also a stop rule on `.app_ram`.
- **Scope is fenced** from 06-03 and 06-04 (no markers, no knob, no screens, no LAYER).

## 3. Enterprise Gaps Identified

### G1: event landing
`npiq_tape_play` runs a half-rate sample only on even `(frame + i)`. A chunk can start on an odd frame (blocks 1
and 7). So `offset >> 1` names a different sample depending on the split, which breaks AC-1's block independence. An
event on an odd last frame has no half-rate sample in its chunk.

### G2: jump during a crossfade
`tape_loop_start` overwrites `old` with `rd` and resets `xf`. The old head's share (`a·vo`, up to 1) vanishes in one
sample, which is a step. With events this happens often: RICOCHET bounces, and two steps closer than 1.45 ms.

### G3: slice under the write head
`tape_inzone` zeros taps behind the newest write by less than the live run (up to G = 135 samples, about 6 ms). At
speed 1 the read head and the write head keep their distance. A forward slice whose start is at or just behind `w`
stays in the zone and is silent until the next event. That is exactly the in-place slice, DRAG 0 to +6 ms. The loop
start avoids this with `NPIQ_TAPE_HEAD`; slices did not.

### G4: quiet early return
The early return skips the per-sample loop. Events there (TAPE empty; a live key with the transport stopped) would be
neither skipped nor counted, so AC-2's counter lies. A pending odd-frame event must also survive this path.

### G5: real-time slice recording
`keys_stamp` records only with `ks.armed`. With focus TAPE, a REC tap toggles the TAPE's arm and restores `ks.armed`
(app.c:1162). `rec_shown` then shows the TAPE's arm. Real-time slice recording is therefore reachable only through an
invisible arm carried over from another focus, so AC-3 as written cannot be met. This is hidden state.

### G6: the app's boot pattern
`demo_beat` (app.c:839) gives TRACK 4 7 steps of note 0 at 1/32. That is also the app's loop clock. Once a loop is
recorded, every step jumps to slice 0: a stutter in every app session. No test covers it, and the plan did not mention
it.

### G7: step 0 off the grid
The loop start is on the grid. DRAG moves the step-0 event, so a bar holds two jumps and a gain bump (1, then
vel/127). This is a defensible design, but it was unstated.

### G8: STEPS note
The STEPS note on TAPE was underspecified. `toggle()` writes `STEPS_NOTE` (60, slice 4) for TRACKS 1–3 and TAPE
alike, and `steps.c` was missing from the files.

### G9: the slice gain's slew
The slew was underspecified (rate, exact end, reset points), and it interacts with the window gain `g`.

### G10: the golden's arm state
The arm state during the golden was unstated. Armed, the record tap includes the TAPE's own output, so the chop is
baked into the loop every pass. The golden would then mix two effects.

### G11: worst-case cost
The worst case keyed on NPIQ_SEQ_QUEUE has no bound on jumps a chunk without G2's rule.

## 4. Upgrades Applied to Plan

### Must-Have (Release-Blocking)

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | G1 landing sample | Objective (A1), AC-1, Task 1 action + tests, mutants | The first half-rate sample at or after the frame, as the loop start; an odd last frame is held to the next chunk; tests for both parities |
| 2 | G2 jump in a crossfade | Objective (A2), AC-1, Task 1 action + tests, mutants | Held until `xf == 0` (the newest wins), at most XF late, `slice_late` |
| 3 | G3 slice in the zone | Objective (A3), AC-1, Task 1 action + tests, mutants | While writing forward, a start in the zone or under HEAD ahead of `w` lands at `w + HEAD`, `slice_near`; RMS test for an in-place slice |
| 4 | G4 skips on the quiet return | Objective (A4), AC-2, Task 1 action + tests, mutants | Counted on every path; a stopped transport is a skip; no line counts nothing |
| 5 | G5 hidden arm | AC-3, Task 2, checkpoint | Behaviour stated truthfully (notes' arm only, never set by REC on TAPE); no REC change; documented; checkpoint question |
| 6 | G6 boot pattern chops | AC-3, Task 2, checkpoint | Measured in tape.txt, stated in EVIDENCE; checkpoint decision (a) clear at boot or (b) keep; the boot pattern is unchanged until then |

### Strongly Recommended

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | G7 two jumps a bar | Objective (A7), AC-2, tests, checkpoint | Kept, stated, tested; something to listen for |
| 2 | G8 STEPS note | AC-3, Task 2, files_modified | A fresh step on TAPE gets 48 + (k−1) mod 8; TRACKS 1–3 keep STEPS_NOTE; steps.c added |
| 3 | Track constant | Objective (A5) | The filter uses `NPIQ_TRACK_TAPE` (index 3) |
| 4 | G9 gain slew | Objective (A6), Task 1, tests, mutants | Exactly XF samples by a stored step; `g·sg·v`; resets listed |
| 5 | G10 golden armed state | Task 2 (render) | Disarmed after the first pass; re-record is a unit test |
| 6 | G11 cost bound | Task 2 (cost) | Event scan × EV_MAX plus jump × 5 a chunk (A2's bound) |

### Deferred (Can Safely Defer)

| # | Finding | Rationale for Deferral |
|---|---------|----------------------|
| 1 | REC on TAPE cannot arm the notes (real-time slice recording UX) | A REC semantics change is Carlos's call and belongs with the TAPE screens (06-04); 06-02 states it and asks at the checkpoint |
| 2 | The app's TAPE loop is demo_beat's TRACK 4 (7 × 1/32), so slices are about 1/256 bar | An app boot pattern change that moves UI and app tests; the checkpoint decision (M6) covers the steps; the loop length goes with 06-04 |
| 3 | Re-recording bakes the chop into the loop each pass when armed | The TAPE's thesis ("regrava o próprio barramento"); tested and stated, not changed |

## 5. Audit & Compliance Readiness

- **Evidence.** The golden prediction is committed before code. EVIDENCE carries the runs, the RT review, the
  mutants, the new state with sizes, and the counters `slice_skips`, `slice_late` and `slice_near`. Every new rule
  has a named test and a mutant, so a silent regression is caught.
- **Silent failures.** G3 (a silent slice) and G4 (uncounted skips) were silent failures. Both now have counters and
  tests.
- **Reconstruction.** The counters and the playhead words let a host check say why a slice did not sound: skipped,
  late, or moved.
- **Ownership.** Two decisions are explicit for Carlos at the checkpoint (M5 and M6). No budget line moves without him.

## 6. Final Release Bar

**Must be true before 06-02 closes:**
- A1–A4 are implemented and tested.
- Every older golden is bit for bit.
- tape_slices is block independent with gcc = clang.
- No silent in-place slice.
- Skips are counted on every path.
- The M5 and M6 questions are answered at the checkpoint.

**Risks if shipped as is (pre-audit):**
- the output depends on the block split;
- clicks on close events;
- silent slices at 100 %;
- an app whose recorded loop stutters by default.

**Sign-off:** I would sign the plan as amended.

---

**Summary:** Applied 6 must-have and 6 strongly-recommended upgrades. Deferred 3 items.
**Plan status:** Updated and ready for APPLY.

---
*Audit performed by PAUL Enterprise Audit Workflow*
*Audit template version: 1.0*
