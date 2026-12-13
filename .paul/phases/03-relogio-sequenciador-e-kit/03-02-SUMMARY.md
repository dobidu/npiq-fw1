---
phase: 03-relogio-sequenciador-e-kit
plan: 02
subsystem: core
tags: [kit, synthesis, ricochet, time-deviation, budgets]
requires:
  - phase: 03-relogio-sequenciador-e-kit
    provides: core/clock, core/seq (events, KIT instrument mask, queues), host/seq_render, check_onsets.py
provides:
  - core/voice/kit (8 synthesized mono instruments, settings, crossfade, choke, fixed headroom)
  - RICOCHET in core/seq (one ball per voice, exact Q7 gaps, decay, rise, cut at emit)
  - core/util/dspmath.h (sin_pi, sin_turn, wrap1, exp2, decay60)
  - tests/test_kit.c, golden tests/golden/kit_beat.sha256, make golden-kit, make demo-kit
  - make cost per-block estimates for the sequencer and the KIT
  - docs/KIT.md, RICOCHET in docs/SEQ.md, the 03-02 budget rebalance in docs/BUDGETS.md
affects: [03-03 (engine and app: the KIT renders TRACK 0, RT-01 handover now covers KIT and RICOCHET settings), phase 4 (FM 320 and CLOUD 260 cycles: voice counts follow), 03-04 [M0] (cost calibration decides whether the lines move back)]
key-decisions:
  - "CPU lines rebalanced (Carlos): KIT 2460, sequencer 220; later parts cut; frame fully allocated"
  - "npiq_event stays 16 B: no memcpy on the target"
  - "RICOCHET cut decided at emit time, in time order: block-independent"
  - "Envelopes flushed below 1e-20 per 256-frame chunk: no subnormals, golden unchanged"
duration: ~2h40, 2026-12-12
completed: 2026-12-12T21:25:00-03:00
description: "KIT of 8 synthesized instruments and RICOCHET (AC-06) in core/, on the host: bounce onsets exact on audio, KIT golden gcc = clang in every block size, approved by ear"
type: Summary
about: "npiq FW-1"
---

# Phase 3 Plan 02: the KIT and RICOCHET — Summary

**TRACK 0 has a sound, and RICOCHET bounces exactly.**
- **KIT:** 8 synthesized mono instruments (kick, snare, closed and open hat, clap, low and high tom, click), no
  samples. Each has tune, decay, level, pan and color, a 32-sample crossfade on retrigger and choke, and a fixed
  ceiling: all 8 on one sample peak at 0.729, bound 0.9.
- **RICOCHET (AC-06):** a hit throws a ball whose gaps follow gravity and restitution in exact Q7 integers. On
  audio, every bounce onset is within 0 samples of a Fractions oracle, both directions. One ball per voice; the
  next hit cuts it, decided at emit time, so the result doesn't depend on block size.
- **Golden:** `kit_beat.sha256` `8f882216…`, the same on gcc and clang and in blocks 1 to 4 096.
- **Cost:** KIT 1 180 cycles a frame, sequencer 109, both within their new lines × 2.
- **Carlos listened and approved** (2026-12-12).

## Acceptance Criteria Results

| Criterion | Status | Notes |
|---|---|---|
| AC-1: RICOCHET timing (AC-06) | Pass | onsets 0 samples off; gaps within 0.68 samples of I1 · rᵏ; inverted = reversed gaps; min-gap stop; tempo change moves nothing |
| AC-2: intensity, pitch, voices | Pass | velocity non-increasing, k · rise cents; per-instrument settings; cut rule both ways (bounces after the hit gone, before it kept); dropped 0 |
| AC-2b: safe settings | Pass | every field swept past the setter; no zero gap, overflow, NaN or Inf |
| AC-3: the KIT | Pass | every numeric threshold met (values in the evidence); retrigger margin ×1.3 (D1) |
| AC-4: golden, block independence | Pass | gcc = clang, 6 block sizes; protected re-pin target; pinned once, never changed |
| AC-5: RT, cost, RAM | Pass | RT review approved with S3; cost within the rebalanced lines (D2); RAM 6 740 B of 24 576 |
| AC-6: Carlos listens | Pass | approved as is: no sound changes, golden unchanged |

## Deviations

D1–D8 are in 03-02-EVIDENCE.md. The ones that matter next:
- **D2, the budget rebalance:** KIT 880 → 2 460, sequencer 120 → 220, reserve 490, FM 320, CLOUD 260, WEAR 230,
  REVERB 140, ECHO 120, TAPE 100, MIX 60, LIMITER 60, PUMP 30. 6 cycles unallocated. Phase 4 plans FM and CLOUD
  voice counts against these lines; the M0 calibration may give cycles back.
- **D5, the event stays 16 B:** a larger event makes the target compiler call `memcpy`; the symbol check now
  catches that.
- **A test gap found in APPLY:** a cut made at queue time passed every check. `test_rico_cut_keeps` closes it.

## Issues found and fixed

- RT-02 (S2): envelopes went subnormal while a voice still sounded (744 622 voice-frames in 5 s). Flushed below
  1e-20 per chunk; `test_no_subnormal`.
- The JieLi target link failed on `memcpy` for the 20 B event (D5).

## Deferred

- RT-01 (S3): KIT and RICOCHET settings are written field by field; 03-03 hands UI edits over at a block boundary.
- Hats' FM aliasing near 18.6 kHz at high tune and color: accepted by ear; revisit only if it shows up in use.
- `npiq_kit_trigger` cost not estimated (the cost tool doesn't follow `tbh` jump tables).
- FTZ on pi32v2 still unverified; the KIT no longer depends on it.

## Skill audit

| Expected | Invoked | Notes |
|---|---|---|
| /dsp-implementer (required) | ✓ | derivations in KIT.md and SEQ.md, pure objects, property tests (block independence, silence, n = 0, no NaN/Inf, no subnormals) |
| /rt-safety-reviewer (required) | ✓ | report in the evidence: approved with S3 (RT-01 carried); RT-02 found and fixed |
| /aliasing-auditor (optional) | – | not run: hats aliasing noted, accepted by ear |

## Next

03-03: the STAGE and TIME live in the app: the engine renders the sequencer and the KIT, KEYS/STEPS, per-step
locks, recording, and RT-01's block-boundary handover. 02-05 and 03-04 wait for M0.
