# 05-07 EVIDENCE — limiter peak hold, echo ADAA1, D2, phase 5 aliasing audit, WEAR options

Date: 2026-12-23. Branch `phase-1-recon`. Task commits: a7b400b (Task 1a, the hold), b4d044e (Task 1b, ADAA1),
40b905e (Task 1c, D2), c5bfa88 (Task 2, the grid, before measuring), 9650357 (Task 2, the audit), Task 3 (this
file). Each change is its own commit, so a rejected one can be `git revert`ed.

## Runs (all rc=0)

| Command | Result |
|---|---|
| `make test` (gcc and clang) | every test binary 0 failed; `test_mix` 2 947 checks; `test_echo` 135; `test_scope` 80; gcc and clang agree (d065e8d6, fm aeb52a04, cloud 981c5389); every golden at blocks 1 7 64 128 256 1000 random; "ui golden ok: 30 scenes"; "AC-15 wear sweep ok" |
| `make sanitize` | rc=0 |
| `make target` | rc=0; `sizeof(npiq_engine)` 24 464 (the 05-05 guard in `tests/sizeof_engine.c` widened by the 8 B, with its comment) |
| `make cost` | rc=0; the parts below |
| `make ui-rules` | "ui rules ok" |
| `make app-test` | "simulator scripts ok"; signal ok, wear_ui ok |
| `make demo-app` | rc=0 |
| `make app-device` | built, NOT installed; `.app_ram` 45 324 B; image 238 248 B |
| `make alias-phase5` | rc=0; model check ok |
| `make demo-close` | rc=0; `build/demo-close/` |
| `unshare -rn make emu-smoke` | pass (a hint): screen identical to the reference at 1 900 ms, 7 colours playing; audio correlation 1.0000 with the host render |

**Mutants** (every script, after the changes): mix 33/33 (8 new: the hold), fx 43/43 (ADAA1 and the half sample),
scope 32/32 (D2; the script also gained `ui/wear.c`, missing since 05-06), wear 27/27, pump 35/35, engine_fm 18/18,
engine_cloud 17/17, engine_pitch 20/20, engine_sound 18/18, mts 20/20, fm 26/26, cloud 20/20.

## Goldens: prediction and actual

Predicted before any change (Task 1, audit S-4):
- **Limiter**: every golden scenario rendered with `--no-limiter` equals its golden (fm, cloud_beat, pitch_beat,
  sound_beat, mix_beat, wear_beat, fx_beat, pump_beat), so the limiter never acts in any golden: the hold moves none.
  The kit golden and the core fixture do not go through the limiter.
- **Echo**: only `fx_beat` has echo feedback (fx_demo fb 70 %, edited to 115 %): only it moves.
- **D2**: no audio golden (the tap only reads); the SIGNAL scenes whose residual is drawn from a render move.

Actual:
- `fx_beat` c14492f1 → **9da7e8b4** (`GOLDEN_UPDATE=1 REASON="05-07 first-order ADAA on the echo loop's soft clip, read
  delay -1/2 at Fs/2 (predicted: the only golden with echo feedback)"`). Every other audio golden unchanged: core
  d065e8d6, kit 8f882216, fm_beat 0e87274d, cloud_beat 4ce52326, pitch_beat 66e60cb9, sound_beat f9cbb208, mix_beat
  2010241f, wear_beat 605a4d60, pump_beat a77518bb, fm aeb52a04, cloud 981c5389.
- UI 886a1c96816b9065 → **39d43084d35178a4**: `signal-p1-wear` and `signal-p1-wear100` only (REASON "05-07 D2: the
  scope's entries are each group's peak residual frame; signal-p1-wear and signal-p1-wear100 move, 28 unchanged").

## AC-1: the hold

- `NPIQ_LIM_HOLD` 221 = round(0.005 × 44 117.647); tested frame by frame: exact length, re-armed by an attack at frame
  100, p·g == thr exactly is no attack, carried across a chunk edge, kept by a panic; the release after it is the
  05-01 one (`test_lim_release_and_snap` holds 221 frames first).
- Bit for bit below the threshold, the bound ≤ thr, the block independence: the 05-01 tests, kept and passing.
- State +4 B.
- **Peak and RMS on the mix tour** (`build/demo-close/close.txt`, every 2 s): equal before and after to 0.01 dB in
  every window, including 20–30 s pushed into the limiter (peak −1.00 … −2.34 dBFS, RMS −17.5 … −17.7). Largest
  sample difference −43.4 dBFS. No golden moved, so there is no golden peak/RMS to report.
- **Aliasing** (05-01 grid): 0 → **12 of 16** meet the 04-04 threshold; the kick's highs −66.8 → **−73.0 dB**. The
  four 1 kHz cases still fail (1.2 and 6.4 dB short): the sampled peak repeats its pattern every 8.5 ms, longer than
  the hold (docs/ALIASING.md "Phase 5"). The AC asked "every case still under the threshold": **not met for 1 kHz**;
  for the checkpoint.

## AC-2: ADAA1 on the echo loop

- The clip's ADAA (closed form inside the knee, ±0.8 beyond on one side, the quotient clamped to ±1 across it, the
  midpoint under eps 1e-3), the half sample given back on the head before the guard clamp.
- `test_adaa_clip`: u = u1, the knee ±1 ulp, a wide crossing, beyond, 200 000 random pairs: finite, within ±0.8, the
  inside quotient within 2e-7 of double.
- `test_repeat_spacing`: each pass takes 0.5 ± 0.05 samples more than a plain double loop (at fb 50 and 90 %), and
  the head is base − wow − 0.5 within 0.05.
- `test_short_guard` (added in Task 3): at time 0 (20 ms) with the wow, every block size, 3 s: no clamp, the head's low
  point = target − wow − ½ within 0.1; a base forced onto the guard is clamped and counted.
- The 05-03 checks pass: ceiling 0.8, 120 % bounded over 60 s, exact zeros, wow ±0.2000 %.
- **Per-repeat loss** (`close.txt`, a 20 ms burst at −24 dBFS, tone open; dB a pass):

  | fb | f0 | before | after | change | cos(π f / (Fs/2)) |
  |---|---|---|---|---|---|
  | 50 % | 1 kHz | −6.11 | −6.21 | −0.10 | −0.09 |
  | 50 % | 5 kHz | −7.75 | −10.47 | −2.71 | −2.42 |
  | 50 % | 10 kHz | −10.08 | −29.38 | −19.30 | −16.71 |
  | 90 % | 1 kHz | −0.98 | −1.08 | −0.10 | −0.09 |
  | 90 % | 5 kHz | −2.62 | −5.28 | −2.66 | −2.42 |
  | 90 % | 10 kHz | −4.90 | −22.96 | −18.07 | −16.71 |

  The audit's prediction holds. At 10 kHz, near the loop's band edge (Fs/4), the repeats now vanish after one or
  two passes. **For Carlos:** accept, or give the loss back in the tone (a high shelf in the loop: a stated change).
- **Aliasing** (05-03 grid): 42 of 48 numbers better (by up to 19.6 dB), 4 worse by up to 2.6 dB (120 %, where the loop
  self-oscillates). The loop still fails the grid's measure, as in 05-03 (wow smear counted as alias).
- On the FX tour, peak and RMS within 0.1 dB in every 2 s window (110–120 % at 20–30 s: RMS −0.04 to −0.07 dB).
- State: `npiq_fx` 284 → 288 B on the target (the 4 B `cu`), within 360.

## AC-3: WEAR saturation (measured; the decision is the checkpoint's)

`build/gcc/wear_options.txt`; docs/ALIASING.md "Phase 5" has every table.
- **Model check: ok**: (c)'s model matches the C within 0.05 dB in all 16 cases.
- ADAA2's eps from the float32 run: **0.03** (largest error 3.4e-5 against a quadrature of the hat; below 0.01, float32
  loses up to 1.2e-3). No case where float32 is more than 3 dB worse than double.
- Passes of 16: **(c) 4, (a) 7, (b) 10**.
- Dry/wet alignment at 50 %: (c) −1.47 dB at 10 kHz; (a) −4.75 (wet 1 behind), −2.76 with the dry delayed 1; (b)
  −0.17. (a) is Bilbao's 3-tap mean on a linear signal: a zero at Fs/3, so at 100 % it removes a 15 kHz fundamental
  (−28 dB) and its SAR goes negative.
- Engage of (b) from the bypass: raw +312 % over (c)'s largest step (a −14.5 dBFS click); primed still +10 % (the
  path is 2.5 samples late); a 16-tick crossfade from the bypass passes (−1.3 %).
- Cost ×2 (upper bound): (c) 476.9; (a) 2 099.0 (+1 619, 33 % of the ceiling); (b) 1 298.8 (+818, 17 %). State: (a)
  +8 B (+16 with the dry delay); (b) +96 B and 4 B for the crossfade, leaving the engine 12 B.
- Listening: `build/demo-close/wear_sat100_*` (the firmware's (c) on a 5 kHz sine; every `*_model.wav` is the Python
  model, labelled).

## AC-4: D2

- Each entry is its group's frame with the largest |worn − clean|, the earliest on a tie; the group in progress
  (`k`, `br`, `bc`, `bw`) and the chunk's clean frames (scratch, 512 B) are in the app's `npiq_scope`; nothing on
  `bus_chunk`'s stack (its frame 48 → 56 B: the compiler's, not a buffer).
- `test_scope`, frame by frame (1-frame renders, 40 000 frames, on the WEAR demo and the loud mix): every pair comes
  from one frame of its group (clean exact, worn within 1 of the output), every entry is the group's largest residual,
  none below the 05-05 point sample (the group's first frame, captured when k = 1); the tie goes to the first frame
  (QUIET, residual 0); the clean tap is before WEAR (every frame's clean value equal with WEAR off); the index 65 → 66
  entries with ph 1 → 0 and k 3 → 0; turning on drops an open group; split independence kept.
- **signal.txt** (WEAR 40, the pump demo, a fixed render): residual columns ≥ 1 px off the ZERO-LINE **161 of 192
  (83.9 %) before, 179 of 192 (93.2 %) after**. The two shots (`signal_wear40_{before,after}.png`) look alike: at WEAR
  40 the residual is slow (the compressor and the wow), so the peak and the point sample are close.
- Cost: SCOPE 23.9 → **135.2** cycles/frame ×2 (the clean call now converts every frame; only while SIGNAL page 1 is
  shown). `npiq_scope` 1 036 → **1 560 B**, from `NPIQ_RAM_FREE`.

## AC-5: aliasing audit

docs/ALIASING.md "Phase 5": the threshold and grid committed first (c5bfa88), then the results (9650357):
classification, before/after per source, the reverb, mix and pan listed as linear, PUMP re-confirmed (every number
equal to 05-04), the verdicts P1–P4 for the checkpoint. `make alias-phase5` reruns all of it.

## AC-6: cost and sizes

| part (cycles/frame × 2, static upper bound) | before | after | change |
|---|---|---|---|
| LIMITER (`npiq_limit` + hold) | 154.4 | 178.4 | +24.0 |
| ECHO (`npiq_echo_run` 102.2 → 210.8, the loop with ADAA1) | 378.4 | 487.4 | +109.0 |
| SCOPE (D2) | 23.9 | 135.2 | +111.3 |
| whole instrument render | 7 963.2 | 8 207.6 | +244.4 (183 % of 4 496; reported, not a gate) |

"Before" is make cost on 5d06d38 (the commit before 05-07) in a scratch worktree.

- `sizeof(npiq_engine)` 24 456 → **24 464** (112 B left). `npiq_scope` 1 560 B. `.data+.bss` 119 452 → 119 980 B.
- **`.app_ram` 44 928 → 45 324 B, over `NPIQ_RAM_RAMCODE` 45 056 by 268 B.** What grew (target functions):
  `npiq_echo_run` 402 → 738 B, `npiq_limit` 194 → 228, `fx_tick` 1 390 → 1 410, `npiq_limit_init` +4,
  `npiq_fx_init` +2. The build does not check this line (fm1-base's ramcode.py checks only the calls). SRAM has
  274 848 B free. Not moved: **for Carlos** (raise the line by 512 B, or send something cold to XIP).
- Stack frames (target objects, locals): `npiq_echo_run` 28 → 52 B, `scope_tap` +12 B, `npiq_limit` +4 B,
  `bus_chunk` 48 → 56 B.

## RT review (rt-safety-reviewer; entry: the audio interrupt's `npiq_render`)

No S1, no S2.
- **RT-01 [S3] core/fx/echo.h `fx_echo_clip`**: one float division a half-rate sample, only on a knee crossing, under
  |du| ≥ 1e-3 (the eps branch), the result clamped to ±1. u is bounded (the line is int16, fb ≤ 1.2), so no Inf/NaN
  reaches it; `cu` is flushed by `fx_flush` with the rest of the loop's state (denormals). Contract only: a
  variable-time path (division) on crossings, already the case in WEAR (05-02). No fix.
- **RT-02 [S3] core/mix/limiter.c**: the hold is an integer count, no new division; the attack's division (05-01) is
  unchanged. The `NPIQ_LIM_DMAX` cap keeps the gain above 0 for +Inf input, so the hold can never hold a mute.
- **RT-03 [S3] core/engine.c `scope_tap`**: writes app-owned memory (scratch, the group, the rings) from the
  interrupt, XIP through `NPIQ_FAR` (allowed in `ram_code_allow` for `bus_chunk`). The UI reads only the rings and
  `n` (volatile, `n` last); the group and the scratch are the audio side's alone. `npiq_engine_scope_on` writes `k` and
  `ph` before `on` from the UI: the render does not touch the scope while `on` is 0, and on one core it cannot run
  between the UI's stores and observe a half state that matters (an interrupt before `on = 1` sees off). m ≤
  `NPIQ_ENGINE_CHUNK` (the render's chunking), so the scratch never overruns.
- No allocation, lock, I/O, flash or printf added. No black boxes: every function reached is in `core/`.
- Verdict: **approved with S3**.

## Deviations

1. **The limiter's gain floor (`NPIQ_LIM_DMAX`).** Not in the plan. With the hold, +Inf made d = 1 exactly (gain 0)
   and the hold kept it muted (`test_lim_nan_inf` failed). d is capped at 1 − 2⁻²⁴. Two mutants cover it.
2. **AC-2's "fb 0 bit for bit with 05-03" is not met.** The half sample given back on the head moves every read,
   including fb 0: the first repeat lands one Fs sample earlier (within the ±2 of `test_time`). It follows from the
   compensation the same AC asks for.
3. **A pre-existing finding.** The echo loop's period is the target minus the converters' round trip (about 5.04 Fs
   samples) since 05-03: the first repeat is on time, each later one 0.11 ms early. Documented in docs/FX.md, not
   changed.
4. **D2: an entry appears only when its group is complete.** With 7 frames, 1 entry (not 2 as with the point sample);
   the index lags the render by at most 3 frames. The UI is unaffected (it reads whole windows).
5. **An equivalent mutant left out** of `mutate_fx.py` (the ADAA midpoint at u instead of the mean: equal at the flat
   knee); a comment says so.
6. **AC-4's property on "random signals"** is tested frame by frame on three demo signals (WEAR, loud, quiet) rather
   than random noise; every frame of 40 000 is checked.
7. **`mutate_scope.py`** did not build since 05-06 (`ui/wear.c` missing from its list): fixed.
8. **The AC-1 aliasing wording** ("every case under the threshold") is not met at 1 kHz (above).
9. **`host/ui_render.c`** gained a non-golden scene `signal-p1-wear40`, and **`host/fx_tone.c`** a `burst` mode, for
   `make demo-close` (host files outside Task 3's list).
10. **`.app_ram` over its line** by 268 B (above): stopped at the line, for the checkpoint.

## For the checkpoint

1. **WEAR saturation**: (c) accept (recommended), (a) ADAA2 (not recommended), or (b) 2× with a 16-tick crossfade.
2. **The hold**: keep (recommended); the 1 kHz cases accepted, or a 10 ms hold / true-peak detector.
3. **ADAA1 in the echo loop**: keep (recommended); the darker repeats accepted, or given back in the tone.
4. **D2**: keep.
5. **RAM**: `.app_ram` 268 B over `NPIQ_RAM_RAMCODE` (raise by 512 B, or move code to XIP). Engine 112 B left.
6. **Cost**: +244.4 cycles/frame ×2 (upper bound), nothing gated.

## Decision (Carlos, 2026-12-23) and Task 5

"pode seguir com suas recomendações e pode dividir o plano se for necessário": every recommendation accepted, the plan
not split (Task 5 needs no core/ change).
1. WEAR saturation: **(c)**, as built. No core/ change; docs/ALIASING.md and docs/WEAR.md record it with the numbers.
2. The hold: kept; the 1 kHz cases accepted.
3. ADAA1 in the echo loop: kept; the darker repeats accepted (no tone change, `fx_beat` stays 9da7e8b4).
4. D2: kept.
5. `NPIQ_RAM_RAMCODE` 45 056 → **45 568** (`NPIQ_RAM_FREE` 6 144 → 5 632): `.app_ram` 45 324 B leaves 244 B.

No commit reverted. STATE Deferred: D2 and the peak hold removed (done); the accepted aliasing and the echo loop's
period added; the RAM code and render ×2 lines updated. Rerun after the decision, all rc=0: `make test` (gcc and
clang), sanitize, target, cost, app-test, app-device (built, NOT installed).
