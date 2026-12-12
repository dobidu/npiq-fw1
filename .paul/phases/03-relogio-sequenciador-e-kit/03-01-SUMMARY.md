---
phase: 03-relogio-sequenciador-e-kit
plan: 01
subsystem: core
tags: [clock, sequencer, time-deviation, drag, jitter, polymeter]
requires:
  - phase: 02-esqueleto-host-first
    provides: core/ harness, budgets, cost tool, NPIQ_HOT
provides:
  - core/clock (exact integer clock, 384 ticks per beat)
  - core/seq (DRAG per TRACK and per KIT instrument, JITTER, polymeter, probability, A:B, fill, 16 locks)
  - core/util/hash.h
  - host/seq_render, tests/test_seq.c, tests/check_onsets.py, tests/check_seq_blocks.sh
  - target_cost.py --per-block with @N bounds
  - docs/SEQ.md
affects: [03-02 (KIT voices and RICOCHET read these events), 03-03 (engine and app wiring; RT-01 handover)]
key-decisions:
  - "KIT steps carry an instrument mask; per-instrument DRAG"
  - "Tempo change keeps the beat phase exactly"
  - "Probability varies per loop; seed mode applies to JITTER"
duration: ~2h, 2026-12-12
completed: 2026-12-12T23:59:00-03:00
description: "Exact integer clock and sequencer in core/: AC-04 (DRAG ±1 sample, measured on audio at 0 error), AC-05, AC-07 proven on the host; 35 cycles/frame by the static model"
type: Summary
about: "npiq FW-1"
---

# Phase 3 Plan 01: the clock and the sequencer — Summary

**TIME DEVIATION is exact on the host.**
- **Clock:** an integer clock with no rounding at all. One step per tempo, `bpm100 × 17 / 11 718 750` ticks
  per sample, at the FM-1's odd sample rate.
- **Events:** they land on their sample with up to half a step of lookahead, and they don't depend on block
  size.
- **AC-04 on audio:** measured from a click render, a 20 ms DRAG on the snare is +882 samples with **0 error**,
  and the kick stays on the grid.
- **AC-05:** JITTER repeats with a fixed seed and varies with a live one.
- **AC-07:** 16- and 5-step TRACKS meet at step 80.
- **Cost:** 35 cycles a frame in the static model, 58 % of the sequencer's budget with the ×2 factor.

## Acceptance Criteria Results

| Criterion | Status | Notes |
|---|---|---|
| AC-1: exact integer clock | Pass | per-tick oracle over 10⁶ samples × 11 tempi; block independence; tempo change (D2, D7) |
| AC-2: exact events, lookahead, DRAG (AC-04) | Pass | event log and audio onsets; clamp; tempo jumps keep order; per-instrument KIT DRAG (D1) |
| AC-3: JITTER (AC-05) | Pass | fixed = repeat, live = differ, 0 = 0, uniform |
| AC-4: polymeter (AC-07) | Pass | 80; divisors exact |
| AC-5: probability, conditions, locks | Pass | 50 % within 45–55 %; A:B exact; fill; 16 locks, 17th refused (D3) |
| AC-6: RT rules, cost | Pass | symbol check, target build, 35 cycles a frame (× 2 = 70 ≤ 120); golden unchanged; RT review approved with one S3 for 03-03 |

## Deviations

D1–D8 are in 03-01-EVIDENCE.md. Two matter for what comes next:
- **D1:** a KIT step plays a mask of instruments, so the KIT voice in 03-02 gets one event per instrument.
- **RT-01 (S3):** in 03-03 the UI must hand pattern edits over at a block boundary.

## Skill audit

| Expected | Invoked | Notes |
|---|---|---|
| /dsp-implementer (required) | ✓ (procedure applied) | derivation in SEQ.md, pure object, property tests (block independence, n = 0 in the harness, determinism) |
| /rt-safety-reviewer (required) | ✓ (procedure applied) | report in the evidence: approved with one S3 |

## Next

03-02: the KIT voices (8 synthesized instruments) and RICOCHET (AC-06), on the host.
