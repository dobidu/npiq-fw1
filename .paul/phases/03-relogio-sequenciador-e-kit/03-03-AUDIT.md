# Enterprise Plan Audit Report

**Plan:** .paul/phases/03-relogio-sequenciador-e-kit/03-03-PLAN.md
**Audited:** 2026-12-13
**Verdict:** conditionally acceptable → ready after the upgrades below (applied)

---

## 1. Executive Verdict

Conditionally acceptable. The architecture (double pattern, pointer swap at a block start, no lock or copy in
the render) is the right one for a single-core ISR audio path. As written, though, the plan left the swap's
meaning undefined against the sequencer's lookahead queue. That is the core of AC-3 ("never a mix"), so the
central test could not have been written unambiguously. The UI-side protocol also allowed a lost edit, and AC-6
could not pass with the cost tool as it stands. With the four must-haves applied I would approve it.

## 2. What Is Solid

- Probe mode and `npiq_init` unchanged; instrument mode as a separate init, so d065e8d6 is protected by
  construction, not by care.
- Goldens, the five UI PNGs and the 03-01/03-02 tests in DO NOT CHANGE; equality with kit_beat 8f882216 in
  every block size is a strong end-to-end oracle.
- Render chunking to ≤ 256 frames keeps the event bound independent of the caller's block size.
- Words written by one side only, plus `volatile`, is sufficient on one core with the render in an ISR
  (no reordering across the ISR boundary at the compiler level; no other core).
- Device boundaries are explicit (nothing installed; `make app-device` builds only).
- Negative checks are planned, not just positive tests.

## 3. Enterprise Gaps Identified

1. **Swap vs lookahead.** The sequencer schedules up to NPIQ_SEQ_CHUNK samples ahead into per-TRACK queues, and
   RICOCHET balls precompute their gaps when thrown. "Old pattern up to the swap block, new after" is false
   for queued events. Without a definition the interleaving test either fails or is weakened ad hoc.
2. **Handover STALE state.** After the ack the writable buffer holds the old pattern. If edit_begin were allowed
   before edit_sync, the next publish would revert the previous edit. This is a silent lost edit.
3. **Cost tool vs trigger.** npiq_kit_trigger still compiles to a `tbh` jump table (03-02 deferred issue).
   A per-block estimate of npiq_render calls it, so `make cost` would fail and AC-6 could not be met.
4. **Event buffer bound.** "Size from the worst case, dropped counted" turns overflow into a silent drop of a
   hit. The bound must be derived from the limits and proven by a worst-case test.
5. **Pattern shape changes at the swap.** A shorter length with pos past it, a div change with a DRAG now over
   ½ step: neither was defined.
6. **Transport word semantics.** Edge versus level was unstated: two toggles between blocks are ambiguous. The
   RNG reset at start was also unstated, and "fresh engine" equality depends on it.
7. **Lost input while busy.** The `trk` mirror is removed, but nothing holds knob deltas while the handover is
   PENDING/STALE.
8. **Dot vs sound drift.** If live.c re-derives clamps and unit conversions, the drawing can disagree with the
   audio. This breaks the product's core promise ("measured, visible").
9. **Unity gain identity.** AC-1 equality assumes the master gain at unity is exactly 1.0f, as in seq_render.

## 4. Upgrades Applied to Plan

### Must-Have (Release-Blocking)

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | Swap semantics vs lookahead queue and thrown balls | AC-3, Task 1 | Queued events, thrown balls and sounding voices keep old values; steps scheduled after the swap use the new pattern; reference = same engine with the swap forced; DRAG latency bound asserted |
| 2 | STALE buffer edit loses the previous edit | AC-3, Task 1, verification | EDITABLE/PENDING/STALE state machine; edit_begin refused until edit_sync; mutation test |
| 3 | make cost cannot follow the trigger's jump table | AC-6, Task 3, verification | Remove `tbh` (direct per-kind calls) or estimate trigger × bound; "not available" fails AC-6 |
| 4 | Event buffer overflow = silent dropped hit | AC-6, Task 1, verification | Bound derived and static-asserted; worst-case pattern test dropped = 0 (engine and sequencer); negative check with a buffer one too small |

### Strongly Recommended

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | Length shrink / div change at the swap | AC-3, Task 1 | pos wraps to 0; grid phase kept; DRAG re-clamped; tested |
| 2 | Transport edge/level, RNG reset | AC-2, Task 1 | Level semantics; RNG and loop reset at start; two starts identical; playhead 0xFF when stopped |
| 3 | Knob deltas lost while busy | AC-4, Task 2 | Pending-delta accumulator; 10 detents in 10 frames = +10 |
| 4 | live.c re-deriving core's clamps | Task 2 | Use core's functions; dot dev10 checked against the emitted event dev |
| 5 | Unity gain identity | Task 1 | Assert npiq_out_gain(4096) == 1.0f in the AC-1 test |

### Deferred (Can Safely Defer)

| # | Finding | Rationale for Deferral |
|---|---------|----------------------|
| 1 | The four playhead words can be read at slightly different blocks | Display only; one step of skew for one frame is invisible, and no audio decision reads them |
| 2 | Pattern persistence / format versioning | Save/load is phase 7 and out of scope here; the pattern is RAM-only in this plan |
| 3 | Memory barriers beyond `volatile` | Valid only while the render is an ISR on the single core (HANDOFF §4); documented in CORE.md as an assumption to revisit if that changes |
| 4 | Time of edit_sync's ~5 KB copy in the main loop | Not on the audio path; measured on the device at 03-05 [M0] |

## 5. Audit & Compliance Readiness

- **Evidence:** the goldens, sizeof, cost and RT review go to 03-03-EVIDENCE.md, as in 03-02. The negative
  checks now cover the two new failure modes: the stale edit and a buffer that is too small.
- **Silent failures:** dropped events and lost detents were the two silent paths. Both are now asserted at 0 or
  exact.
- **Reconstruction:** the engine exposes dropped/late counters and the published words. app_expect makes them
  observable in the simulator scripts.
- **Ownership:** each word has one writer (UI or render), stated in the API. Carlos owns the checkpoint.

## 6. Final Release Bar

- Must be true: both goldens and the UI PNGs unchanged. The handover state machine and swap semantics tests
  pass, including the mutations. make cost includes the trigger and fits the lines × 2. Worst-case dropped = 0.
  The RT review is S3 at most. Carlos approves the demo.
- Remaining risk if shipped as-is: the barrier assumption holds only for single-core ISR rendering. The
  edit_sync time on the device is unmeasured.
- Sign-off: yes, with the upgrades applied.

---

**Summary:** Applied 4 must-have + 5 strongly-recommended upgrades. Deferred 4 items.
**Plan status:** Updated and ready for APPLY

---
*Audit performed by PAUL Enterprise Audit Workflow*
*Audit template version: 1.0*
