---
phase: 05-desvio-de-sinal
plan: 07
subsystem: core/mix limiter, core/fx echo, core/engine scope tap, aliasing audit
tags: [limiter, peak-hold, adaa, echo, scope, d2, aliasing, wear, budget, c99]
requires:
  - phase: 05-desvio-de-sinal
    provides: limiter (05-01), WEAR chain (05-02), tape echo (05-03), PUMP (05-04), SIGNAL scope tap (05-05), wear visual (05-06)
provides:
  - limiter 5 ms peak hold (NPIQ_LIM_HOLD 221 frames) with a gain floor 1 - 2^-24
  - first-order ADAA on the echo loop's cubic clip at Fs/2, the half sample given back on the read head
  - D2: each scope entry is its group's peak |worn - clean| frame (earliest on a tie), group and scratch in npiq_scope
  - phase 5 aliasing audit in docs/ALIASING.md (limiter, echo, PUMP, WEAR saturation; linear paths listed), make alias-phase5
  - WEAR saturation options measured ((a) ADAA2, (b) 2x, (c) as built): (c) kept by Carlos
  - make demo-close, the cost model's 2-loop SCOPE part and the --wear-options estimates
affects: [phase 6 RAM and cycle margins, M0 CPU calibration (render x2 8 207.6), M0 listening of echo repeats and the 1 kHz limiter case]
key-files:
  created: [tools/alias/wear_options.py, tools/alias/wear_options_kernels.c, tools/alias/close_demo.py,
            .paul/phases/05-desvio-de-sinal/05-07-EVIDENCE.md]
  modified: [core/mix/limiter.c, core/mix/limiter.h, core/fx/echo.c, core/fx/echo.h, core/fx/fx.c, core/engine.c,
             core/engine.h, core/budget.h, tests/test_mix.c, tests/test_echo.c, tests/test_scope.c, tests/mutate_mix.py,
             tests/mutate_fx.py, tests/mutate_scope.py, tests/sizeof_engine.c, tools/cost/render_cost.py, host/fx_tone.c,
             host/ui_render.c, Makefile, docs/ALIASING.md, docs/BUDGETS.md, docs/CORE.md, docs/FX.md, docs/MIX.md,
             docs/UI.md, docs/WEAR.md, CHANGELOG.md]
key-decisions:
  - "WEAR saturation stays ADAA1 as built, option (c): 4 of 16 pass; (b) 2x + 16-tick crossfade documented (+818 x2, +100 B) if it is heard"
  - "Limiter hold kept; the four 1 kHz cases (1.2 and 6.4 dB short) accepted"
  - "Echo ADAA1 kept; the darker repeats (-2.7 dB at 5 kHz, about -19 dB at 10 kHz a pass) accepted, no tone change"
  - "D2 kept"
  - "NPIQ_RAM_RAMCODE 45 056 -> 45 568 (Carlos, 2026-12-23); NPIQ_RAM_FREE 6 144 -> 5 632"
patterns-established:
  - "Aliasing threshold and grid committed before measuring (c5bfa88 before 9650357)"
  - "Options modelled in Python are trusted only after the as-built option's model matches the C within 1 dB in every case"
  - "ADAA2 eps chosen from a float32 step-by-step model, not from double"
  - "A cost 'before' column comes from make cost on the previous commit in a scratch worktree, never git stash"
duration: one session
started: 2026-12-23T11:00:00-03:00
completed: 2026-12-23T18:30:00-03:00
description: "Phase 5 closed on the host: limiter 5 ms peak hold, ADAA1 in the echo loop, D2 peak-residual scope, phase 5 aliasing audit with the WEAR saturation options measured ((c) kept), RAM code line +512 B"
type: Summary
about: "npiq FW-1"
---

# Phase 5 Plan 07: Phase 5 close Summary

**The master limiter now holds its gain for 5 ms after an attack. On the 05-01 grid, 12 of 16 cases meet the 04-04
aliasing threshold, up from 0. The echo loop's clip has first-order ADAA, with the half sample given back on the read
head. On the 05-03 grid, 42 of 48 numbers are better. The SIGNAL scope draws each group's largest residual frame
(D2): columns off the ZERO-LINE at WEAR 40 rose from 83.9 % to 93.2 %. docs/ALIASING.md now holds the phase 5 audit,
which `make alias-phase5` reruns. The three WEAR saturation options were measured, and Carlos kept the as-built
ADAA1. Only `fx_beat` and two SIGNAL UI scenes moved, both as predicted. `NPIQ_RAM_RAMCODE` rose 512 B, with Carlos's
approval.**

## Performance

| Metric | Value |
|--------|-------|
| Duration | one session (plan, audit and APPLY on 2026-12-23; commits 14:47 → 15:52) |
| Tasks | 5 of 5 (4 auto, 1 checkpoint:decision) |
| Commits | a7b400b, b4d044e, 40b905e, c5bfa88, 9650357, c48fcd2, 451e154 |
| Files | 39 changed, +2 016 / −157 (5 of them goldens) |

## Acceptance Criteria Results

| Criterion | Status | Notes |
|-----------|--------|-------|
| AC-1: Limiter peak hold | Pass, with one accepted exception | `NPIQ_LIM_HOLD` 221. The tests cover the exact length, re-arming, p·g == thr exactly (no attack), the chunk edge and panic. Bit for bit below the threshold, the bound ≤ thr and block independence still hold. State +4 B. Peak and RMS on the mix tour moved ≤ 0.01 dB. No golden moved, as predicted. Aliasing went from 0 to 12 of 16. The four 1 kHz cases still fail, and Carlos accepted them (deviation 8) |
| AC-2: ADAA1 on the echo loop's clip | Pass, with one deviation | The tests cover the closed form, the eps branch and the knee: finite, within ±0.8, and 2e-7 from double. The half sample is given back (`test_repeat_spacing`), and the shortest time keeps the guard (`test_short_guard`). The 05-03 checks are kept. Per-repeat loss was measured and accepted. Aliasing: 42 of 48 numbers better. `npiq_fx` 284 → 288 B. fb 0 is not bit for bit with 05-03 (deviation 2) |
| AC-3: WEAR saturation, measured and decided | Pass | (c)'s model is within 0.05 dB of the C in all 16 cases. The float32 run sets eps 0.03, and no case is > 3 dB worse than double. Passes: (c) 4, (a) 7, (b) 10. Alignment at 50 %, the engage of (b) with a 16-tick fix, and costs ×2 are measured. Carlos picked (c), so there is no core/ change and the bypass stays bit for bit |
| AC-4: D2, the SIGNAL residual's peak | Pass | Each entry is its group's peak frame, earliest on a tie. The partial group and the 512 B scratch are in `npiq_scope`; `bus_chunk` gained no buffer. Tested frame by frame over 40 000 frames on 3 signals (deviation 6). No entry is below the point sample, and split independence is kept. SCOPE 23.9 → 135.2 ×2. `npiq_scope` grew 1 036 → 1 560 B. With the scope off, every audio golden is bit for bit. signal.txt: 83.9 % → 93.2 %. 2 SIGNAL scenes were regenerated with REASON |
| AC-5: Phase 5 aliasing audit | Pass | The threshold and grid were committed before measuring. The section covers classification, before/after and verdicts P1–P4 for the limiter, echo, PUMP (re-confirmed, every number identical) and WEAR saturation. Mix, pan and reverb are listed as linear. Every case over the threshold carries Carlos's decision. `make alias-phase5` passes (rc=0) |
| AC-6: Nothing else regresses; budgets stated | Pass | Only `fx_beat` moved (c14492f1 → 9da7e8b4), as predicted; gcc = clang at every block size. UI changed in 2 of 30 scenes (39d43084). sanitize, target, cost, ui-rules, app-test, demo-app and app-device pass; app-device was built, not installed. Engine 24 464 B, 112 B left. `.app_ram` 45 324 B was over the old line by 268 B; the line rose 512 B, leaving 244 B. Every mutation script catches 100 %. emu-smoke passes under `unshare -rn` (a hint) |

## Accomplishments

- The limiter's release no longer ripples between peaks. Kick highs went from −66.8 to −73.0 dB, and 12 of 16 grid
  cases now pass. The new gain floor stops +Inf input from holding a mute.
- The echo loop's self-oscillating clip is antialiased at Fs/2 at no time cost: the half sample is given back on the
  read head. The loop low-pass this adds is measured and documented.
- SIGNAL shows the residual's peak, not a point sample, so short transients between beats stay visible.
- The phase 5 aliasing audit is complete and reruns from one target. The WEAR saturation trade-off is costed for
  later: (b) 2× with a crossfade costs +818 cycles ×2 and +100 B.

## Task Commits

| Task | Commit | Type | Description |
|------|--------|------|-------------|
| Task 1a: limiter hold | `a7b400b` | feat | `NPIQ_LIM_HOLD` 221, gain floor 2⁻²⁴, test_mix, 8 mutants |
| Task 1b: echo ADAA1 | `b4d044e` | feat | `fx_echo_clip` ADAA1, read head −½ at Fs/2, `fx_beat` regenerated |
| Task 1c: D2 | `40b905e` | feat | group peak in `scope_tap`, scratch in `npiq_scope`, test_scope rewrite, 2 UI goldens |
| Task 2: grid | `c5bfa88` | docs | phase 5 threshold and grid, before measuring |
| Task 2: audit | `9650357` | feat | wear_options.py + target kernels, `alias-phase5`, verdicts P1–P4 |
| Task 3 | `c48fcd2` | docs | make cost (SCOPE 2 loops, `--wear-options`), demo-close, docs, EVIDENCE |
| Task 4 | — | checkpoint | Carlos: "pode seguir com suas recomendações" |
| Task 5 | `451e154` | chore | decision applied: RAMCODE +512 B, docs, STATE deferred |

## Files Created/Modified

| File | Change | Purpose |
|------|--------|---------|
| `core/mix/limiter.c`, `.h` | Modified | hold counter, `NPIQ_LIM_DMAX` |
| `core/fx/echo.c`, `echo.h`, `fx.c` | Modified | `fx_echo_clip` ADAA1 (`cu` state), `NPIQ_ECHO_ADAA_DELAY` 0.5 |
| `core/engine.c`, `.h` | Modified | D2 tap: group (`k`, `br`, `bc`, `bw`) and clean scratch in `npiq_scope` |
| `core/budget.h` | Modified | `NPIQ_RAM_RAMCODE` 45 568 (Carlos) |
| `tests/test_mix.c`, `test_echo.c`, `test_scope.c` | Modified | hold, ADAA, spacing, short guard, D2 frame-by-frame |
| `tests/mutate_mix.py`, `mutate_fx.py`, `mutate_scope.py`, `sizeof_engine.c` | Modified | new mutants; `ui/wear.c` in scope list; guard +8 B |
| `tools/alias/wear_options.py`, `wear_options_kernels.c` | Created | options model (double and float32) and target-compiled kernels for cost |
| `tools/alias/close_demo.py` | Created | peak/RMS windows, per-repeat loss, model WAVs, signal.txt |
| `tools/cost/render_cost.py` | Modified | SCOPE 2 loops, `--wear-options` |
| `host/fx_tone.c`, `host/ui_render.c` | Modified | `burst` mode; non-golden `signal-p1-wear40` scene |
| `Makefile` | Modified | `alias-phase5`, `demo-close`, kernels object |
| `docs/ALIASING.md`, `BUDGETS.md`, `CORE.md`, `FX.md`, `MIX.md`, `UI.md`, `WEAR.md`, `CHANGELOG.md` | Modified | phase 5 audit, decision, budgets, behaviour |

## Decisions Made

| Decision | Rationale | Impact |
|----------|-----------|--------|
| WEAR saturation (c), as built | (a) costs +1 619 ×2 for 3 more passes and makes a comb at 50 %. (b) costs +818 and needs a crossfade. The render ×2 is already at 183 % | 12 of 16 cases are accepted as over the threshold; (b) stays on file for M0 listening |
| Limiter hold kept, 1 kHz accepted | The sampled peak's 8.5 ms pattern is longer than the hold; a 10 ms hold or true-peak would cost more | 4 cases over the threshold, documented |
| Echo ADAA1 kept, darker repeats accepted | The loss is cos(πf/(Fs/2)), as predicted; a tape echo darkening per pass fits | `fx_beat` 9da7e8b4; no tone change |
| D2 kept | Fills more of the residual at WEAR 40 | +111.3 cycles ×2, but only while SIGNAL p1 is open; +524 B in `npiq_scope` |
| `NPIQ_RAM_RAMCODE` +512 B | `.app_ram` was 268 B over; SRAM has 274 848 B free | `NPIQ_RAM_FREE` 5 632; 244 B of RAM code left |

## Deviations from Plan

### Summary

| Type | Count | Impact |
|------|-------|--------|
| Auto-fixed | 3 | Gain floor, mutate_scope build, guard widened: essential |
| Scope additions | 2 | `burst` mode and a non-golden scene for demo-close |
| AC wording not met | 2 | AC-1 1 kHz aliasing; AC-2 fb 0 bit for bit. Both shown at the checkpoint and accepted |
| Test form | 2 | D2 property on 3 demo signals; one equivalent mutant left out |
| Deferred | 2 | Accepted aliasing; echo loop period (pre-existing) |

**Total impact:** no scope creep. Every unmet AC wording was measured, shown and accepted by Carlos.

### Auto-fixed Issues

**1. Limiter: +Inf held a mute**
- **Found during:** Task 1a
- **Issue:** With the hold, +Inf made d = 1 (gain 0), and the hold kept it there; `test_lim_nan_inf` failed
- **Fix:** d capped at `NPIQ_LIM_DMAX` = 1 − 2⁻²⁴, with two mutants covering it
- **Commit:** a7b400b

**2. `mutate_scope.py` did not build**
- **Found during:** Task 1c
- **Issue:** `ui/wear.c` had been missing from its source list since 05-06
- **Fix:** added; 32/32
- **Commit:** 40b905e

**3. `sizeof_engine` guard**
- **Found during:** Task 1c
- **Issue:** the 05-05 `scope_fits` guard is exact, and the engine grew 8 B
- **Fix:** guard widened `+ 4u + 8u`, with a comment
- **Commit:** 40b905e

### Other deviations

- AC-2: fb 0 is no longer bit for bit with 05-03. The compensation the same AC asks for moves every read; the first
  repeat lands 1 Fs sample earlier, within `test_time`'s ±2.
- D2: an entry appears only when its group is complete, so the index lags the render by at most 3 frames. The UI is
  unaffected.
- `mutate_fx.py` leaves out one equivalent mutant (the midpoint at u, which equals the mean at the flat knee). A
  comment says so.
- `test_short_guard` was added in Task 3. The `fx_sin` sign means the wow phase is 0.25, not 0.75.

### Deferred Items

- Phase 5 aliasing accepted (limiter 1 kHz, echo loop on the grid's measure, WEAR (c) 4 of 16). (b) is on file. → STATE Deferred
- Echo loop period = target − the converters' round trip (≈ 5.04 Fs samples, since 05-03): each repeat after the
  first arrives 0.11 ms early. Pre-existing, documented in docs/FX.md, not changed. → STATE Deferred

## Issues Encountered

| Issue | Resolution |
|-------|------------|
| scipy not available under `python3 -I` | `lfilter` replaced by a pure-Python allpass |
| `"%"` in an argparse help string | escaped `%%` |
| demo SIGNAL scene snapshot empty (peak_min 0 broke the loop early) | `peak_min < 0` = fixed-length render then snapshot |
| `test_short_guard` failed twice | `tgt` set with the base (no glide); wow phase 0.25 (`fx_sin` is −sin) |
| Doc numbers off on a first pass | Corrected from the measurements: echo 42/48 better, (c) A2k worst −31.4 dBFS, `npiq_fx` 288 B |

Skill audit: all required skills invoked ✓ (/dsp-implementer before Task 1, /rt-safety-reviewer on Task 1 (approved
with S3; RT-01–03 in EVIDENCE), /aliasing-auditor on Task 2). Task 5 had no core/ change, so no second RT review was needed.

## Next Phase Readiness

**Ready:**
- Phase 5 is complete on the host: mix bus, limiter with hold, WEAR, echo with ADAA1, FDN reverb, PUMP, SIGNAL screen
  with D2, wear visual, CLEAN SCREEN, and the aliasing audit.
- Phase 6 (TAPE and glitch) can read the TAPE tap point and the master chain as fixed.

**Concerns:**
- The render ×2 is 8 207.6 against 4 496 (183 %, static upper bound). The M0 calibration decides.
- 244 B of RAM code is left, and the engine has 112 B. TAPE (≤ 256 KiB) lives outside both, but its loop code
  will need RAM code or XIP.
- `NPIQ_RAM_FREE` is 5 632 B; `npiq_scope` uses 1 560 B of it.

**Blockers:**
- None for the host. Phase 5 [M0] (CPU and screen worst case on the device) waits for M0.

---
*Built with PAUL Framework v1.4 · https://chrisai.cv/skool · https://youtube.com/@chris-ai-systems*
*Phase: 05-desvio-de-sinal, Plan: 07*
*Completed: 2026-12-23*
