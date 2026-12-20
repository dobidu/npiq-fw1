---
phase: 05-desvio-de-sinal
plan: 02
subsystem: core/wear
tags: [wear, saturation, adaa, bitcrush, sample-and-hold, wow-flutter, noise, compressor, c99]
requires:
  - phase: 05-desvio-de-sinal
    provides: mix bus and master limiter (05-01), bus_chunk
provides:
  - master block in the pattern (WEAR macro + six stage overrides, 8 B)
  - WEAR chain on the master bus, between the mix and the limiter
  - npiq_log2 in core/util/dspmath.h
  - wear_beat golden, make demo-wear, make alias-wear, WEAR part in make cost
affects: [05-03 echo + reverb, 05-04 PUMP, 05-05 SIGNAL screen, 05-06 close, phase 7 SCENE]
key-files:
  created: [core/wear/wear.c, core/wear/wear.h, host/wear_tone.c, tools/alias/wear_aliasing.py, tests/test_wear.c,
            tests/mutate_wear.py, tests/golden/wear_beat.sha256, docs/WEAR.md]
  modified: [core/engine.c, core/engine.h, core/seq/pattern.h, core/seq/seq.c, core/seq/demo.c, core/seq/demo.h,
             core/util/dspmath.h, core/budget.h, app/npiq/units/core_unit.c, host/render.c,
             tools/cost/render_cost.py, Makefile, tests/sizeof_engine.c, tests/test_pitch_track.c, tests/mutate_*.py,
             docs/BUDGETS.md, docs/CORE.md, docs/FLASH-MAP.md, CHANGELOG.md]
key-decisions:
  - "WEAR cost recorded for M0; no cycle line moves (Carlos 2026-12-20)"
  - "NPIQ_RAM_RAMCODE 36 864 -> 40 960 (Carlos 2026-12-20)"
  - "ADAA1 kept; saturation aliasing over the 04-04 threshold accepted for now; rate/bits images are the effect"
duration: one session
completed: 2026-12-20
description: "WEAR on the master: six-stage degradation chain driven by one macro, block-size independent; old goldens bit for bit"
type: Summary
about: "npiq FW-1"
---

# Phase 5 Plan 02: WEAR on the master — Summary

**The master bus now has WEAR: saturation, rate, bits, wow/flutter, noise/crackle and a compressor. One macro drives
the six stages in order, and each stage can be set on its own. Control runs on a 32-frame tick, so the output is bit
for bit the same under any block split. With WEAR off, every old golden and the 18 UI scenes are unchanged.**

## Acceptance Criteria Results

| Criterion | Result | Evidence |
|---|---|---|
| AC-1: master block; zero = no WEAR | Pass | 8 B block at the end of `npiq_pattern` (2 776 B); `npiq_pattern_master_set` clamps and counts; 10 old goldens and 18 scenes unchanged |
| AC-2: the macro walks the chain; each stage alone | Pass | stretches as fixed; monotonic, saturation first, compressor last; overrides; a stage at 0 is bit for bit identity |
| AC-3: each stage measured | Pass | h3 at 10 % ≤ −60 dBc, −14.3 dBc at 100 %; level ±1 dB; rate 2 kHz ±1 %; ≤ 17 levels; pitch swing ±0.59 %; hiss ±2 dB; crackle rate; comp −10.2 dBFS, attack/release |
| AC-4: real-time contract | Pass | bit for bit at blocks 1/7/64/128/256/1000/4096/random; ramp-out ≤ 1e-3; cleared turn-on; NaN/Inf sanitised; state kept across panic/stop/pattern; RT review approved with S3 |
| AC-5: golden, cost, RAM, aliasing; nothing regresses | Pass | wear_beat 605a4d60 (gcc = clang, every block size); cost, RAM and aliasing stated and decided at the checkpoint; 191/191 mutants caught; emu-smoke pass (a hint) |

## Task Commits

| Task | Commit | Description |
|---|---|---|
| Plan | `9b10dea` | 05-02 PLAN |
| Audit | `cb9a729` | 3 must-have, 6 strongly-recommended applied |
| Task 1 | `a40fe06` | WEAR chain, master block, test_wear, wear_beat, mutants |
| Task 2 (grid) | `4117065` | aliasing grid and threshold, fixed before measuring |
| Task 2 | `3bac3f5` | cost, aliasing, demo-wear, docs, EVIDENCE |
| Task 3 | `2faa3a5` | checkpoint decisions, RAM code line |
| Unify | unify commit | SUMMARY, STATE |

## Verification

- `make test` (gcc, clang), sanitize, target, cost, ui-rules, app-test, demo-app, demo-wear, alias-wear,
  app-device (built, not installed): all rc=0. After the RAM line moved: test, target, app-device rc=0 again.
- Mutants: wear 27/27, mix 25/25, engine_fm 18/18, engine_cloud 17/17, engine_pitch 20/20, engine_sound 18/18,
  mts 20/20, fm 26/26, cloud 20/20.
- `unshare -rn make emu-smoke`: screen identical, audio correlation 1.0000 (a hint).
- RT review: S1 0, S2 0, S3 2 (the ring zeroed in the call at turn-on; a division on the ADAA knee crossing);
  approved with S3.

Numbers (cycles/frame ×2): WEAR 1 135.0 (line 230; saturation 476.9 of it), KIT + SEQ 3 061.5 of 3 063, whole render
6 525.6 of 4 496 (145 %). `sizeof(npiq_wear)` 724 of 900; `sizeof(npiq_engine)` 24 056 of 24 576; `.app_ram`
37 680 B of 40 960. Aliasing: saturation fails the 04-04 threshold in 12 of 16 cases, both ADAA1 and the plain curve;
ADAA1 is 0–19 dB better in every case.

## Decisions Made

| Decision | Rationale | Impact |
|---|---|---|
| Demo heard, stages and macro accepted as built | Carlos, at the checkpoint | none |
| WEAR cost recorded for M0, no line moves | as with MIX and LIMITER; calibration decides | the reserve stays 407 |
| `NPIQ_RAM_RAMCODE` 36 864 → 40 960 | WEAR's 4 344 B of code is all on the audio path | `NPIQ_RAM_FREE` 14 336 → 10 240; 3 280 B left |
| ADAA1 kept; aliasing at high drive accepted for now | better than the plain curve everywhere; meeting the threshold needs oversampling or ADAA2 | later plan |
| Rate and bits images accepted | they are the effect (HANDOFF 5.4) | none |

## Deviations from Plan

| Type | Count | Impact |
|---|---|---|
| Auto-fixed | 6 | correctness or size; no scope creep |
| Scope additions | 0 | |
| Deferred | 1 | saturation aliasing at high drive |

1. **`npiq_wear_run`.** The run function was renamed from `npiq_wear`, which clashed with the struct's typedef.
2. **End values `_e`.** The coefficients land exactly on stored end values at each tick. Without them they drifted,
   and the wow never turned off.
3. **`wexp2` and `wsin` out of line.** This cut wear.o's .text from 5 048 to 4 344 B. The golden is unchanged.
4. **Mutants replaced.** The rate/bits swap is equivalent (the two stages commute). It was replaced by "rate before
   saturation" and "compressor before noise". Ring zeroing and the full-ring wait guard one property, so one mutant
   removes both. `mutate_mix` "limiter skipped" was re-pointed past the WEAR call.
5. **Cost model.** The ring is zeroed once a block, not once a run: targets change only at a call's start.
   `npiq_wear_set`'s single loop shows up as 5 overlapping loops in clang's output, each bounded as a whole 6.
6. **BUDGETS.md `NPIQ_RAM_USED` row.** It was missed when the RAM line moved, and `check_budget_doc` caught it.

## Next Phase Readiness

**Ready:** WEAR sits on the master, ahead of the limiter. The macro and its overrides in the master block are ready
for the 05-05 SIGNAL screen and the phase 7 SCENE morph.

**Concerns:**
- CPU: the whole render is at 145 %. ECHO (120), REVERB (140) and PUMP (30) are still to come. M0 calibration
  decides. Cheaper saturation is the biggest lever (477 of 1 135).
- `sizeof(npiq_engine)` leaves 520 B, so 05-03 must keep its echo and reverb lines outside the engine struct
  (NPIQ_RAM_ECHO / NPIQ_RAM_REVERB).
- RAM code leaves 3 280 B.

**Blockers:** none.

Skill audit: all required skills invoked (/dsp-implementer, /rt-safety-reviewer, /aliasing-auditor) ✓

---
*Phase: 05-desvio-de-sinal, Plan: 02 · Completed: 2026-12-20*
