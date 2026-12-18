---
phase: 04-fm-cloud-e-desvio-de-tom
plan: 02
subsystem: core (voice: FM TRACK engine, 4 operators, 8 algorithms, voice pool)
tags: [c99, fm, synthesis, voice-pool, aliasing, cost-model, host-first]

requires:
  - phase: 04-01
    provides: core/pitch (npiq_pitch_inc, npiq_pmod), the TUNING tables
  - phase: 03-07
    provides: the cost model (target_cost.py), the symbol check, the test harness, the KIT's render contract
provides:
  - npiq_fm: voice pool (1..6 voices, poly with oldest-note stealing, mono-legato with last-note priority), events as an array (offset, type, note, vel), 32-sample crossfade on steal and mode switch
  - npiq_fm_voice: 4 sine operators, 8 algorithms, feedback on operator 4 (mean of two, 0.3 turn at 7), control-rate envelopes on the pmod tick, sample-exact onset, velocity by table
  - npiq_fm_patch_init: the default patch (band cap on)
  - the band cap (patch.bandlimit): Carson's rule through the graph, one index factor per note
  - npiq_pmod_hold (core/pitch): the pitch modulation once a tick
  - tools/cost/fm_cost.py, tools/alias/fm_aliasing.py, tests/mutate_fm.py, make demo-fm, make alias-fm
affects: [04-03 FM in the engine, sequencer and app (V = 2 provisional), CLOUD (reuses the table sine and the pool shape), SOUND screen, M0 calibration]

tech-stack:
  added: []
  patterns:
    - "one operator at a time: six small kernels (src/mod/fb × set/add), carriers add straight into the output"
    - "stages as bit flags and dispatch by bit tests, so clang emits no jump table and the cost model counts one path"
    - "the cost model composes exact per-call and per-sample parts of out-of-line functions (fm_cost.py)"
    - "a segment ends where a crossfade ends, so the sum order is the same at any block size"
    - "mutation script with per-mutant file and test, originals restored in finally"

key-files:
  created: [core/voice/fm.h, core/voice/fm.c, core/voice/fm_sine.c, tests/test_fm.c, tests/check_fm_wav.py, tests/mutate_fm.py, host/fm_demo.c, host/fm_tone.c, tools/cost/fm_cost.py, tools/alias/fm_aliasing.py, tools/tables/gen_fm_sine.py, tools/cost/test_target_cost.py, docs/FM.md, .paul/phases/04-fm-cloud-e-desvio-de-tom/04-02-EVIDENCE.md]
  modified: [core/pitch/pmod.h, core/pitch/pmod.c, tests/test_pitch.c, tests/sizeof_engine.c, tools/cost/target_cost.py, Makefile, docs/CORE.md, docs/BUDGETS.md, docs/PITCH.md, CHANGELOG.md]

key-decisions:
  - "Carlos (plan): own 4-op in C99, 8 algorithms, feedback on op 4, poly + mono-legato, voice count from measured cost"
  - "Table sine (1 024 points, linear) over the polynomial: 30× more accurate and cheaper (D4)"
  - "Carlos (first checkpoint): a cost round with a stop rule; band cap on by default; feedback residual accepted"
  - "Carlos (Task 5): NPIQ_CYC_FM stays 230 until the M0 × 2 calibration; V = 2 provisional for 04-03; D11 approved"

patterns-established:
  - "a new core module ships with a mutation script, an RT review and a cost entry in make cost"

duration: three sessions (2026-12-14, 2026-12-15 pause, 2026-12-18)
started: 2026-12-14T14:21:04-03:00
completed: 2026-12-18T20:49:21-03:00
description: "The FM voice: own 4-operator engine in C99 with 8 algorithms, feedback, tick envelopes, poly and mono-legato, band cap; measured, audited and heard; 2 voices with 12 events at 846.8 cycles/frame × 2 against a 230 line, decided at M0"
type: Summary
about: "npiq FW-1"
---

# Phase 4 Plan 02: the FM voice — Summary

**core/voice/fm is the FM TRACK's own 4-operator engine: 8 algorithms, feedback on operator 4, envelopes on the
32-sample pitch tick, sample-exact onsets, a pool of up to 6 voices (poly and mono-legato) and a band cap that keeps
the widest carrier under 0.45 Fs. Bit-identical at any block size, gcc = clang (fm hash aeb52a04). After a cost
round, one voice costs 243.0 cycles/frame at × 2 and 2 voices with 12 events 846.8, against a 230 line: Carlos kept
the line until the M0 calibration and set V = 2 provisional. Not in the engine yet; nothing installed (M0 held).**

## Performance

| Metric | Value |
|--------|-------|
| Duration | three sessions, 2026-12-14 to 2026-12-18 |
| Tasks | 3 auto + 1 cost round (Task 4, added at the first checkpoint) + 1 checkpoint, all done |
| Commits | 48dbac9 (T1), b0834d1 + 0b0ddb2 (T2), fac9b5f (T3), 5b80d5e (T4), cd9f031 (T5 decision) |
| Files | 31 changed, +4 941 / −25 |

## Acceptance Criteria Results

| Criterion | Status | Notes |
|-----------|--------|-------|
| AC-1: the 8 algorithms are their graphs | Pass | against a double reference within the derived bound at levels 80 and 99; carrier counts 1,1,1,1,2,3,3,4 found by sound alone |
| AC-2: TUNING's pitch | Pass | worst 0.051 cent (limit 1); ratio and detune worst 0.009 cent (limit 0.1) |
| AC-3: envelopes and velocity | Pass | stage times within one tick; velocity within 1e-4 of the formula (now by table); onset exact to the sample at 51 tick phases |
| AC-4: feedback stable | Pass | finite, peak 1.00000 (bound 1.0011); above Fs/4 −39.7 / −31.0 dB at notes 24 / 48 (−2.6 / −2.4 without the mean); depth 0.3 turn (D1) |
| AC-5: pool and play modes | Pass | 10 000 random events × V 1..6 against a reference model; steal step 0.70 of bound; mono legato, glide back, stack overflow, mode switch |
| AC-6: block-size independence | Pass | bit-identical at 1, 7, 64, 128, 1 000 and random against 256; n = 0 no-op; adds into out; gcc = clang |
| AC-7: cost, RAM, aliasing | Pass | make cost prints the parts and V = 1..6 at 0 and 12 events; table sine chosen on both numbers; npiq_fm 3 312 B (≤ 4 096); band cap: SAR ≥ 73 dB on every case family, feedback residual 37.5 dB (alg 7, fb 7, note 96) accepted |
| AC-8: nothing regresses | Pass | core d065e8d6, KIT 8f882216, 9 UI scenes unchanged; render 3 060.5 / 3 063, SEQ 226.0 / 240; symbols clean; 26/26 mutations |
| AC-9: Carlos listens and sets V | Pass | make demo-fm (7 WAVs, probes 0.006 cent); decision 2026-12-18: line 230 kept until M0, V = 2 provisional |
| AC-10: the cost round | Pass (rule not met) | before/after printed; stop rule 2 voices × 12 events ≤ 570 at × 2 **not met: 846.8**; round ended there as written; sound within 6e-5 of peak, goldens unchanged; bandlimit default 1 |

## Accomplishments

- A complete FM voice in C99 with no libc or libm, no allocation and no jump tables, exact at any block size.
- The cost of a voice cut from 303.3 to 243.0 (× 2) and an event's cut from 1 633 to 462 cycles a voice, with the
  model's own share of that drop (946.1 → 846.8) stated apart from real work removed.
- Aliasing measured and mitigated by the band cap (default on), with the residual stated and accepted.
- fm.o .text 10 182 → 7 300 B, which matters for RAM code in 04-03.

## Files Created/Modified

| File | Change | Purpose |
|------|--------|---------|
| core/voice/fm.h, fm.c | Created | voice, pool, events, band cap, default patch |
| core/voice/fm_sine.c | Created (generated) | 1 024-point sine table, velocity table |
| core/pitch/pmod.h, pmod.c | Modified (additive, D11) | npiq_pmod_hold |
| tests/test_fm.c | Created | AC-1..AC-7 (947 checks) |
| tests/test_pitch.c | Modified | test_hold |
| tests/check_fm_wav.py, tests/mutate_fm.py | Created | WAV probes; 26 mutants |
| host/fm_demo.c, host/fm_tone.c | Created | make demo-fm, make alias-fm |
| tools/cost/fm_cost.py, target_cost.py, test_target_cost.py | Created / Modified | FM cost composition; jump tables |
| tools/alias/fm_aliasing.py, tools/tables/gen_fm_sine.py | Created | aliasing report; table generator |
| Makefile, tests/sizeof_engine.c | Modified | sources, targets, sizes |
| docs/FM.md, CORE.md, BUDGETS.md, PITCH.md, CHANGELOG.md | Created / Modified | design, contract (RT-03), cost tables, hold |

## Decisions Made

| Decision | Rationale | Impact |
|----------|-----------|--------|
| Table sine over polynomial | 30× more accurate, 26 cycles/frame cheaper | 4 100 B rodata in XIP flash; cache misses to check at M0 |
| Feedback 0.3 turn at 7 (D1) | 0.5 turn is noise even with the mean | measured constant in fm.h |
| Band cap on by default (Carlos) | SAR ≥ 73 dB capped vs −15..+6 dB uncapped | bright patches duller at high notes |
| Every voice cut at an event | poly_on needs every voice's exact state | the cut was made cheaper instead |
| Line 230 kept, V = 2 provisional (Carlos) | × 2 is the largest uncertainty; 846.8 × 2 = 423 × 1 | risk: FM may exceed its line until M0 |

## Deviations from Plan

| Type | Count | Impact |
|------|-------|--------|
| Auto-fixed / design | 16 | D1–D16, all confirmed by Carlos (D11 approved 2026-12-18) |
| Scope additions | 1 | Task 4 + AC-10, added by Carlos at the first checkpoint |
| Deferred | 3 | from the audit, plus the FM line to M0 |

- D1 feedback depth 0.3 turn; D2 envelope by formula; D3 events as an array; D4 table sine; D5 pitch held a tick;
  D6 out-of-line structure; D7 band cap; D8 tool changes; D9 fb.wav note per step; D10 alias.wav.
- D11 npiq_pmod_hold in core/pitch (boundary crossed, additive, approved); D12 code shape for the model;
  D13 npiq_fm_patch_init; D14 opv.e removed; D15 cost-round steps measured together; D16 "KIT slack ~340" was wrong:
  the instrument path is at 3 060.5 of 3 063.

## Issues Encountered

| Issue | Resolution |
|-------|------------|
| memset/memmove on target and gcc | volatile pointer loops |
| block-size dependence after a crossfade ended mid-segment | segment ends at the crossfade's end |
| clang turned if-chains into jump tables (model counts every arm) | bit-flag stages and bit-test dispatch; zero .GJT in fm.o |
| two mutants survived (pitch at the tick, band cap halving) | test_pitch_follows and the exact-step band cap check |
| stop rule not met | round ended as the plan says; Carlos decided at Task 5 |

## Next Phase Readiness

**Ready:**
- 04-03 can wire npiq_fm into the engine, sequencer and app with V = 2 and npiq_fm_patch_init as the default.

**Concerns:**
- FM cost (846.8 × 2 at V = 2, 12 events) is far over its 230 line; the M0 × 2 calibration decides the line and V.
- CPU margin is zero elsewhere (render 3 060.5 / 3 063, reserve at its 8.3 % floor).
- RT-01, RT-02 (set_patch only in the render context, bounded by block) and RT-03 (out not in the pool) carry into
  04-03.
- fm.o 7.3 KB of .text against RAM code at 18.4 of 24 KiB if the render must run from RAM.
- Table sine read from XIP flash; denormal/FTZ behaviour on pi32v2 still unverified.

**Blockers:**
- None for host work; device steps stay [M0].

---
*Phase: 04-fm-cloud-e-desvio-de-tom, Plan: 02*
*Completed: 2026-12-18*
