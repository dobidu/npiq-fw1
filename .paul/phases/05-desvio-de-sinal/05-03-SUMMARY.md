---
phase: 05-desvio-de-sinal
plan: 03
subsystem: core/fx
tags: [echo, tape-echo, reverb, fdn, half-band, polyphase-iir, sends, c99]
requires:
  - phase: 05-desvio-de-sinal
    provides: mix bus with send buses (05-01), WEAR on the master (05-02), bus_chunk
provides:
  - FX block in the pattern (8 B: echo time, sync, feedback, tone, return; reverb decay, damp, return)
  - npiq_engine_fx_attach (delay lines outside the engine, static buffers in app and host)
  - tape echo (int16 line at Fs/2, glide, wow, tone and soft clip in the loop, 120 % self-oscillates bounded)
  - FDN reverb (two diffusers, 4 lines, Hadamard, T60 0.3 to 8 s, damp)
  - half-band polyphase IIR converters (Fs <-> Fs/2)
  - fx_beat golden, make demo-fx, make alias-fx, FX part in make cost
affects: [05-04 PUMP, 05-05 SIGNAL screen, 05-06 close, phase 7 SCENE]
key-files:
  created: [core/fx/fx.c, core/fx/fx.h, core/fx/echo.c, core/fx/echo.h, core/fx/reverb.c, core/fx/reverb.h,
            core/fx/halfrate.h, core/fx/fx_tables.h, tools/fx/*, host/fx_tone.c, tools/alias/fx_aliasing.py,
            tests/test_echo.c, tests/test_reverb.c, tests/mutate_fx.py, tests/golden/fx_beat.sha256, docs/FX.md]
  modified: [core/engine.c, core/engine.h, core/npiq.h, core/seq/pattern.h, core/seq/seq.c, core/seq/demo.c,
             core/seq/demo.h, core/budget.h, app/npiq/app.c, app/npiq/units/core_unit.c, host/render.c,
             tools/cost/render_cost.py, Makefile, tests/sizeof_engine.c, tests/test_pitch_track.c, tests/test_wear.c,
             tests/mutate_*.py, docs/BUDGETS.md, docs/CORE.md, docs/FLASH-MAP.md, CHANGELOG.md]
key-decisions:
  - "Order mix -> returns -> WEAR -> limiter kept (Carlos 2026-12-21)"
  - "FX cost recorded for M0; no cycle line moves (Carlos 2026-12-21)"
  - "NPIQ_RAM_RAMCODE 40 960 -> 45 056 (Carlos 2026-12-21)"
  - "Echo loop soft-clip aliasing accepted for now; ADAA1 on the loop's clip goes to 05-06"
duration: two sessions
completed: 2026-12-21
description: "Tape echo and FDN reverb on the send buses at Fs/2, lines attached from outside the engine; old goldens bit for bit"
type: Summary
about: "npiq FW-1"
---

# Phase 5 Plan 03: Echo and reverb on the sends — Summary

**The send buses now feed a tape echo and a small FDN reverb, both at Fs/2 through half-band polyphase IIR
converters. Their returns are summed before WEAR. The delay lines are static buffers in the app and host, attached
at init, so the engine keeps 208 B free for PUMP. A zeroed FX block never runs either effect. Every old golden and
the 18 UI scenes are bit for bit unchanged.**

## Acceptance Criteria Results

| Criterion | Result | Evidence |
|---|---|---|
| AC-1: FX block; zero = no FX; buffers attached | Pass | 8 B block (pattern 2 784 B); `npiq_pattern_fx_set` clamps and counts; attach with NULL or short buffers leaves the effect off; 11 old goldens and 18 scenes unchanged |
| AC-2: the echo, measured | Pass | landing 20–1 000 ms within 0.08 Fs samples; sync at tempo; repeats fall by f ±1 dB; 120 % for 60 s: peak 0.909, no NaN, DC −68 dB; tone 8 kHz → 1.5 kHz ±10 %; wow ±0.2000 %; glide ≤ 1/32 of the gap a tick, steps ≤ 1e-3 over the sine's own |
| AC-3: the reverb, measured | Pass | T60 within 3 % at 0.3 / 1 / 3 / 8 s (threshold ±15 %); damp shortens 8 kHz (0.90 s against 2.64 s at 500 Hz); density ≥ 283 a 10 ms window; ρ = 0.066; stable 60 s at full scale |
| AC-4: real-time contract | Pass | bit for bit at blocks 1/7/64/128/256/1000/random; sends sanitised; clear ≤ 512 B a call, muted until clean; panic fade + clear; exact run rule (the loop runs on unheard at return 0); RT review approved with S3 |
| AC-5: golden, cost, RAM, aliasing; nothing regresses | Pass | fx_beat c14492f1 (gcc = clang, every block size); cost, RAM and aliasing stated and decided at the checkpoint; mutants 226/226 caught; emu-smoke pass (a hint) |

## Task Commits

| Task | Commit | Description |
|---|---|---|
| Plan | `1cdd5a4` | 05-03 PLAN (audited) |
| Task 1 | `59b1646` | FX block, attach, half-rate converters, tape echo, engine wiring |
| Task 2 | `b364cd1` | reverb checks, fx_beat golden, FX mutants |
| Task 3 (grid) | `ab78658` | aliasing grid and threshold, fixed before measuring |
| Task 3 | `7fff416` | aliasing, cost, demo, docs, EVIDENCE |
| Task 4 | `5e35fad` | checkpoint: RAM code line |
| Unify | unify commit | SUMMARY, STATE |

## Verification

- `make test` (gcc, clang), sanitize, target, cost, ui-rules, app-test, demo-app, demo-fx, alias-fx, app-device
  (built, not installed): all rc=0. After the RAM line moved: test, target, app-device rc=0 again.
- Mutants: fx 35/35, wear 27/27, mix 25/25, engine_fm 18/18, engine_cloud 17/17, engine_pitch 20/20,
  engine_sound 18/18, mts 20/20, fm 26/26, cloud 20/20.
- `unshare -rn make emu-smoke`: screen identical, audio correlation 1.0000 (a hint).
- RT review: S1 0, S2 0, S3 3 (256 B of stack in `fx_frames`; RAM code over its line, since moved; 4 exp2 on a tick
  after a block change). Approved with S3.

Numbers (cycles/frame ×2): ECHO 378.4 (line 120), REVERB 580.7 (line 140); the converters are 485.7 of the 959.1.
KIT + SEQ 3 062.7 of 3 063; whole render 7 485.9 of 4 496 (167 %). `sizeof(npiq_fx)` 284 of 360; `sizeof(npiq_engine)`
24 368 of 24 576; `.app_ram` 43 124 B of 45 056. Aliasing: round trip 6 of 6 pass; the echo loop's soft clip aliases
at Fs/2 (reported); the reverb is linear.

## Decisions Made

| Decision | Rationale | Impact |
|---|---|---|
| Demo heard; order mix → returns → WEAR → limiter kept | Carlos, at the checkpoint | WEAR also wears the tails |
| FX cost recorded for M0, no line moves | as with MIX, LIMITER and WEAR; calibration decides | a lower-order half-band is the lever if needed |
| `NPIQ_RAM_RAMCODE` 40 960 → 45 056 | the FX are on the audio path | `NPIQ_RAM_FREE` 10 240 → 6 144; 1 932 B left |
| Echo loop aliasing accepted for now | ADAA1 on the cubic is cheap and closed-form | 05-06, with WEAR's saturation |

## Deviations from Plan

| Type | Count | Impact |
|---|---|---|
| Auto-fixed | 9 | correctness, size or measurement; no scope creep |
| Scope additions | 0 | |
| Deferred | 1 | echo loop aliasing (05-06) |

1. **Loop ceiling 0.9 → 0.8.** At 0.9 the interpolator's overshoot on the saturated loop put the return at 1.023. At
   0.8 the peak is 0.909.
2. **Glide snap.** The head snaps to the target within 1/16 sample. Without it, float precision stalled the arrival.
3. **Reverb rounding.** The lines round to the nearest step above 16 steps and truncate below. Truncating always
   cost half a step a pass, which made long T60s short. Tails still end in exact zeros.
4. **T60 method.** It is measured by interrupted noise. An impulse sat too near the int16 LSB to give a clean
   −5..−35 dB slope.
5. **Ringing threshold.** The line's LSB is 2^-14, not 2^-15. The "quiet" counter runs on exact zeros, which the
   truncation guarantees.
6. **Clear per tick.** Lines are cleared 32 samples a tick (≤ 64 B), below the 512 B a call the plan allowed.
7. **Wow phase.** `npiq_sin_turn` is −sin, so the wow starts downward. The tests model it that way.
8. **Aliasing of the echo.** It is measured with a held sine, not a burst, so the loop reaches its steady state. A
   ±5 % diagnostic column was added after the first run to separate the wow smear from real aliasing.
9. **Mutants strengthened.** Two of 35 slipped through at first ("echo skipped while its tail rings", "clear in one
   go"). `test_unheard` was added and clear progress is now counted on the final tick. Now 35 of 35 are caught.

Also: helpers in fx.c carry an `fx_` prefix (single-unit app build), and two functions became HOT or inline (RAM
code must not call XIP).

## Next Phase Readiness

**Ready:** both effects sit on the sends, with their blocks in the pattern, ready for the 05-05 SIGNAL screen and the
phase 7 SCENE morph. 05-04 PUMP can duck the returns too, because they sum before WEAR.

**Concerns:**
- CPU: the whole render is at 167 %, and PUMP (30) is still to come. M0 calibration decides. The biggest levers are
  WEAR's saturation (477) and the FX converters (486).
- `sizeof(npiq_engine)` leaves 208 B for PUMP's state.
- RAM code leaves 1 932 B; `NPIQ_RAM_FREE` is 6 144.

**Blockers:** none.

Skill audit: all required skills invoked (/dsp-implementer, /rt-safety-reviewer, /aliasing-auditor) ✓
