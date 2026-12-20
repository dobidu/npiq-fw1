---
phase: 05-desvio-de-sinal
plan: 01
subsystem: core/mix
tags: [mix-bus, constant-power-pan, send-bus, peak-limiter, c99]
requires:
  - phase: 04-fm-cloud-e-desvio-de-tom
    provides: FM and CLOUD TRACKS, per-TRACK blocks taken at a call's start
provides:
  - SIGNAL block per TRACK in the pattern (level, pan, echo/reverb sends, PUMP reserved)
  - mix bus with constant-power pan and a fixed 64-sample gain ramp
  - mono echo and reverb send buses, filled, not heard (05-03 uses them)
  - master peak limiter at -1 dBFS before MASTER
  - mix_beat golden, make demo-mix, make alias-limiter
affects: [05-02 WEAR, 05-03 echo + reverb, 05-04 PUMP, 05-05 SIGNAL screen, 05-06 close, phase 7 SCENE]
key-files:
  created: [core/mix/mix.c, core/mix/mix.h, core/mix/mix_tables.h, core/mix/limiter.c, core/mix/limiter.h,
            tools/mix/gen_mix_tables.py, host/limiter_tone.c, tools/alias/limiter_aliasing.py, tests/test_mix.c,
            tests/mutate_mix.py, tests/golden/mix_beat.sha256, docs/MIX.md]
  modified: [core/engine.c, core/engine.h, core/seq/pattern.h, core/seq/seq.c, core/seq/demo.c, core/budget.h,
             host/render.c, tools/cost/render_cost.py, Makefile, docs/BUDGETS.md, docs/CORE.md, docs/FLASH-MAP.md,
             CHANGELOG.md]
key-decisions:
  - "Cost of MIX/LIMITER recorded for M0; no cycle line moves (Carlos 2026-12-20)"
  - "NPIQ_RAM_RAMCODE 32 768 -> 36 864 (Carlos 2026-12-20)"
  - "Limiter aliasing accepted; 5 ms peak hold in 05-06"
duration: one session
completed: 2026-12-20
description: "Mix bus (SIGNAL block per TRACK, constant-power pan, mono sends) and a -1 dBFS master limiter; old goldens bit for bit"
type: Summary
about: "npiq FW-1"
---

# Phase 5 Plan 01: Mix bus and master limiter — Summary

**Every TRACK now goes through a mix bus with level, constant-power pan and two mono send buses, and the master has
a -1 dBFS stereo-linked peak limiter. All nine old goldens and the 18 UI scenes are bit for bit unchanged.**

## Acceptance Criteria Results

| Criterion | Status | Notes |
|---|---|---|
| AC-1: signal block per TRACK, zero = unity | Pass | 8 B a TRACK at the end of `npiq_pattern`; `npiq_pattern_signal_set` clamps and counts |
| AC-2: TRACKS through the mix; old goldens bit for bit | Pass | 9 goldens unchanged; `mix_beat` 2010241f at blocks 1/7/64/128/256/1000/random, gcc = clang |
| AC-3: send buses filled, not heard | Pass | post-level, pre-pan; cleared once when every send turns off |
| AC-4: master limiter | Pass | output ≤ thr exactly in float; release snaps to 1.0f; not in probe mode; aliasing measured: 16/16 below the 04-04 threshold, each 12–40 dB better than the hard clip it replaces; accepted at the checkpoint |
| AC-5: cost, RAM, size; nothing regresses | Pass | figures stated and decided at the checkpoint (below); 118/118 mutants caught; emu-smoke pass (a hint) |

## Task Commits

| Task | Commit | Description |
|---|---|---|
| Plan | `0e7be91` | 05-01 PLAN |
| Audit | `b6df742` | 2 must-have, 5 strongly-recommended applied |
| Task 1 | `a538117` | SIGNAL block, mix bus, send buses, test_mix, mix_beat, mutants |
| Task 2 (grid) | `87813bb` | limiter aliasing grid and threshold, fixed before measuring |
| Task 2 | `8a382e7` | limiter, aliasing, cost, demo-mix, docs |
| Task 3 + unify | unify commit | checkpoint decisions, RAM code line, SUMMARY |

## Verification

- `make test` (gcc, clang), sanitize, target, ui-rules, app-test, demo-app, demo-mix, alias-limiter, app-device
  (built, not installed), cost: all rc=0.
- Mutants: mix 25/25, sound 18/18, pitch 20/20, fm 18/18, cloud 17/17, mts 20/20.
- `unshare -rn make emu-smoke`: screen identical, audio correlation 1.0000 (a hint).
- RT review (rt-safety-reviewer): S1 0, S2 0, S3 3 (cost, `.app_ram`, mix tables in XIP read once per changed
  block); approved.

Numbers (cycles/frame ×2): MIX 205.4 (line 60), LIMITER 154.4 (60), KIT + SEQ 3 062.0 of 3 063, instrument path
3 421.9 of 3 063, whole render 5 391.0 of 4 496 (120 %). `.app_ram` 33 316 B; `sizeof(npiq_engine)` 23 304 of
24 576.

## Decisions Made

| Decision | Rationale | Impact |
|---|---|---|
| Cost figures recorded for M0, no line moves | the whole render is already at 120 %; WEAR, echo, reverb and PUMP still come; calibration decides | the reserve stays 407 |
| `NPIQ_RAM_RAMCODE` 32 768 → 36 864 | the audio path stays out of the XIP cache's way; SRAM has room | `NPIQ_RAM_FREE` 18 432 → 14 336; 3 548 B left |
| Limiter aliasing accepted; 5 ms peak hold in 05-06 | modelled hold passes all 16 cases for about 6 cycles a frame, no latency | 05-06 scope grows |

## Deviations from Plan

| Type | Count | Impact |
|---|---|---|
| Auto-fixed | 4 | needed for correctness or the KIT + SEQ gate; no scope creep |
| Scope additions | 0 | |
| Deferred | 1 | peak hold to 05-06 |

1. **Limiter state stored as d = 1 − g.** Storing g directly, the one-pole release stalled at 0.99989 in float and
   never reached 1.0. Verified by `test_lim_engine` (snap to exactly 1.0f).
2. **`bus_chunk` helper.** Calling the limiter straight from the render's chunk loop changed its register
   allocation (+172 cycles a block) and pushed KIT + SEQ over its line. One call to one out-of-line helper keeps
   the loop as it was (KIT + SEQ 3 062.0).
3. **The KIT writes the send buses first instead of adding.** This avoids a clear per chunk.
4. **Old fm and cloud mutants re-pointed.** They targeted `route_mix`, removed in Task 1.

## Next Phase Readiness

**Ready:** send buses for 05-03, the SIGNAL block (PUMP byte reserved) for 05-04 and 05-05, the limiter for every
later stage.

**Concerns:**
- CPU: the instrument path is 358.9 over its lines and the whole render is at 120 %; WEAR (230), REVERB (140),
  ECHO (120) and PUMP (30) are not spent yet. M0 calibration decides.
- `sizeof(npiq_engine)` leaves 1 272 B: 05-02 WEAR state must be small.
- RAM code leaves 3 548 B.

**Blockers:** none.

Skill audit: all required skills invoked (/dsp-implementer, /rt-safety-reviewer, /aliasing-auditor) ✓

---
*Phase: 05-desvio-de-sinal, Plan: 01 · Completed: 2026-12-20*
