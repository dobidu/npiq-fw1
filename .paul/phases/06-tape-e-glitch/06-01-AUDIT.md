# Enterprise Plan Audit Report

**Plan:** .paul/phases/06-tape-e-glitch/06-01-PLAN.md
**Audited:** 2026-12-23
**Verdict:** conditionally acceptable → ready after the upgrades below (applied)

---

## 1. Executive Verdict

The plan as first written was **not safe to execute**. Its v = 100 % alignment rule made the TAPE read a sample
written a few samples earlier in the same pass. The record tap includes the TAPE's own playback (the (a) decision), so
that rule would have closed a feedback loop a few samples long through the mix and WEAR: ringing, not an overdub.
Three other gaps would have broken stated guarantees:
- block-split independence, while recording, at the head crossing;
- no stale audio after an O(1) erase, when a first pass is cut short;
- grid alignment over time, with free-running loops that drift and do not follow a tempo change.

With the upgrades applied, the plan is conditionally acceptable. Its remaining risk is measured at the checkpoint:
aliasing, cost, and the engine margin.

## 2. What Is Solid

- The line and the TAPE state live in app memory, and the engine grows only by a pointer, a mix channel and a PUMP
  amount. This respects the 112 B engine margin and the 05-03 attach pattern: the line is zeroed at init, outside the
  audio path.
- The TAPE runs from XIP, called once per chunk with NPIQ_FAR, following the CLOUD precedent. It does not need the
  244 B of RAM code.
- The O(1) erase avoids a 256 KiB clear in the interrupt.
- The settings go in the unused pitch slot through a size-checked union, so the pattern and engine sizes do not move.
- The golden prediction (none move) is written before the change, and the aliasing grid is committed before
  measuring, following 05-07.
- The scope limits are explicit (06-02 to 06-04, USB in, persistence, M0).

## 3. Enterprise Gaps Identified

1. **Short feedback loop at v = 100 %.** Reading "record head minus the converters' delay" reads this pass's
   just-written samples. With the TAPE in the record tap, that is a loop a few samples long. The read must lead the
   write by the full read-to-tap round trip D, so that what is played at p is recorded back at p (sound-on-sound).
2. **Block-split dependence while recording.** The render splits a block into chunks starting at the block start, so
   chunk edges depend on the caller's block size. Playback is computed before the record within a chunk. Where the
   read head crosses the write head (v ≠ 100 %, reverse), reading a sample written in the same chunk depends on the
   split. The fix is a head-gap fade over the last G samples written.
3. **Stale audio after an erase.** An erase sets len = 0 without clearing, so a first pass cut short (disarm, stop,
   panic) with len at its planned value would replay old audio. len must be the number of samples written.
4. **Loop clock and grid.** The plan did not say whether the record head runs when not armed. A len in integer
   half-rate samples drifts against a fractional step length, and a tempo change was not specified. The fix: restart
   at TRACK 4's loop start, from the sequencer, sample-accurate. That needs a sequencer output, because TRACK 4's
   playhead only moves on events.
5. **First pass start and playback.** An arm in the middle of a loop must wait for the loop start, or the loop would be
   off the grid. Playback during the first pass must be silent.
6. **Restart jump.** The plan said "the wrap is the only jump", but the restart at a loop start also jumps when
   v ≠ 100 %. Both are now crossfaded.
7. **Zipper.** dub and input had no ramp.
8. **PITCH writes reaching the TAPE's slot.** The union is only safe if nothing writes TRACK 4's pitch:
   `npiq_pattern_pitch_set` must refuse it.
9. **The int16 clamp is a hard clip at Fs/2** and was not in the aliasing grid.
10. **Wrong control in how-to-verify.** The plan said SEL + OP4; the focus is chosen with SEL held + SELECT
    (docs/CONTROLS.md).

## 4. Upgrades Applied to Plan

### Must-Have (Release-Blocking)

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | Short feedback loop at v = 100 % | AC-3; Task 1 | The read leads the write by a measured D; overdub aligned over 10 passes; no same-chunk read at 100 % |
| 2 | Split dependence while recording | AC-3; Task 1; verification | Head gap G fades the taps over recently written samples; split test while recording at 141 % and reversed |
| 3 | Stale audio after a cut-short first pass | AC-2; Task 1; verification | len = samples written; tests for disarm, stop and panic |
| 4 | Loop clock and grid | AC-2; Task 1; files_modified (seq.h/.c) | Heads restart at TRACK 4's loop start (a sequencer word per chunk, not an event); len caps; tempo change specified and tested |

### Strongly Recommended

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | First pass waits for the loop start; silent playback during it | AC-2 | Added |
| 2 | Restart jump crossfaded too | AC-3 | "every jump" crossfaded, both measured |
| 3 | dub and input ramps | AC-2 | 05-01 mix ramp, tested |
| 4 | PITCH writes cannot reach the TAPE's slot | AC-4 | pitch_set refuses TRACK 4, tested; grep in EVIDENCE |
| 5 | Clamp in the aliasing grid | AC-5 | +6 dB into the clamp case |
| 6 | how-to-verify control | Task 3 | SEL held + SELECT |

### Deferred (Can Safely Defer)

| # | Finding | Rationale for Deferral |
|---|---------|----------------------|
| 1 | Soft clip instead of the int16 clamp | Measured first (finding 5); a remedy is chosen at the checkpoint if the clamp's alias is over the threshold |
| 2 | Stereo TAPE | HANDOFF §5.1: mono by design (RAM) |
| 3 | Persistence of the tape's audio | Volatile by design; phase 7 saves only the settings |
| 4 | XIP cache misses of the TAPE | M0 measurement, like the CLOUD |

## 5. Audit & Compliance Readiness

- **Evidence:** the golden prediction is made before the change, the grid is committed before measuring, and EVIDENCE
  holds the RT review, sizes, cost and mutants. This is defensible.
- **Silent failures:** clamps and passes are counted. Attach failures return 0 and keep the TAPE off. A head clamp, if
  any, is counted as in the FX.
- **Reconstruction:** goldens are pinned with a REASON, and the demo WAVs are reproducible from make.
- **Ownership:** budget lines are Carlos's only, and the checkpoint decides aliasing and cost.

## 6. Final Release Bar

- **Must be true:**
  - every existing golden is bit for bit;
  - the overdub is aligned and bounded;
  - output is split-independent while recording;
  - no stale read after an erase;
  - the engine and .app_ram are within their lines;
  - the RT review has no S1 or S2;
  - Carlos approves at the checkpoint.
- **Remaining risk:**
  - the render ×2 is already at 183 % and the TAPE adds to it;
  - XIP cache behaviour is unknown until M0;
  - varispeed above 100 % will alias on bright content, and only its size is unknown.
- **Sign-off:** I would sign this plan with the upgrades applied.

---

**Summary:** Applied 4 must-have + 6 strongly-recommended upgrades. Deferred 4 items.
**Plan status:** Updated and ready for APPLY

---
*Audit performed by PAUL Enterprise Audit Workflow*
*Audit template version: 1.0*
