# 04-01 Evidence

## Task 1: TUNING (commit db8c7d5)

- `core/pitch/tuning.{h,c}`: 8 factory tables (const), 8 user tables in `npiq_tuning_bank`.
  - `npiq_pitch_cents` / `npiq_pitch_inc`.
  - Bank init writes through a volatile pointer: the JieLi build turned the loop into a `memset` call, which
    `check_core_symbols.sh` rejected.
- `tests/test_pitch.c`:
  - AC-1: every factory offset within 0.005 cent of libm's value from the ratios; spot values hand-written.
  - AC-2: 16 tables × 12 references × 128 notes × 17 extra values. Worst **0.0061 cent**; 10 663 cases clamped at
    0.45 Fs; the reference keeps its 12-TET pitch exactly.
  - AC-3: clamps (5 changed), factory slots and bad indexes refused, out-of-range reads give 12-TET.
- 452 973 checks at Task 1.

## Task 2: pmod

| AC | Measured |
|----|----------|
| AC-4 DRIFT | max \|drift\| = D (clamp reached, never exceeded) for D = 10/50/100 × R = 0.05/0.3/1/10 Hz × 3 seeds; RMS 0.584–0.595 D; power above 4R 0.0063 / 0.0063 / 0.0066 / 0.0067 (theory 0.006, limit 0.05); D = 0 exactly 0; seeds 11 / 12345 at 1 Hz: r = −0.0094; same seed bit-identical |
| AC-5 glide | T = 0/1/10/31/100/2 000/10 000 ms × note at tick positions 0/1/17/31/32/45: landing within 32 samples, monotone, no overshoot, exact target afterwards; mid-glide retarget monotone and lands at T; non-legato note exact from its first sample at 40 tick positions |
| AC-6 vibrato | delay 0/1/600/5 000 ms × rate 0.1/5.5/12 Hz: zero before the delay, start ≤ 33 samples after it, peak 95–100 cents (clamped to the depth), first quarter of the fade ≤ 25 % (+ one tick), frequency within 1 % |
| AC-7 blocks | cents and inc paths bit-identical at blocks 1, 7, 64, 128, 256, 1 000 and random; inc path worst **0.0057 cent** from `npiq_pitch_inc` per sample (vibrato 100 ct at 12 Hz, 10 ms glides); n = 0 leaves the state untouched; settings clamps |

**Cost** (`make cost`, model): `npiq_pmod_run_inc`, one voice, one 256-frame block, all modulation on: 4 575
cycles = **17.9 cycles/frame, 35.7 at ×2, 16 % of NPIQ_CYC_FM** (after the RT-01 floor: 4 611 = 18.0, 36.0 at ×2). The loops are restructured as an outer loop per
tick (@9) and an inner loop per sample (@256), so the tick counts 9 times and not 256. No line moved. The render is
unchanged at 3 060.5 of 3 063.

**RAM**: `sizeof(npiq_pmod)` = 100 B (host and target); `npiq_tuning_bank` 192 B; factory tables 192 B rodata.

### Deviations during Task 2

- **D1 glide rounding.** A glide time shorter than about one tick rounded to a jump; 1 ms at tick offset 1 landed
  at 0 instead of 44. Now one tick (landing at r + 32) is used when it is closer to T than a jump. Error ≤ 31.5
  samples either way.
- **D2 retarget.** The pending ramp kept moving away from a new legato target for up to 32 samples (not
  monotone). A legato note now holds the ramp at the current value until the next tick, then glides; the
  vibrato's current swing folds into the start.
- **D3 vibrato clamp.** `npiq_sin_turn` can overshoot 1 by about 0.001, so the swing is clamped to ±depth (AC-6
  "within ±V").
- **D4 loop shape.** Outer loop per tick, inner per sample, for the cost model (same samples bit for bit; tests
  unchanged).

## RT safety review (/rt-safety-reviewer)

Entry points:
- Future audio path: `npiq_pmod_run_inc`, `npiq_pmod_run`, `npiq_pmod_note`, `npiq_pmod_set`, `npiq_pitch_inc`,
  `npiq_pitch_cents`, `npiq_tuning_get`.
- UI side: `npiq_tuning_set_user`, `npiq_tuning_bank_init`, `npiq_pmod_cfg_clamp`.

Call graph: `tick`, `advance`, `soft1`, `sqrt_pos` (static), plus `npiq_exp2`, `npiq_sin_turn`, `npiq_wrap1` and
`npiq_rng_*` (core/util headers, audited in 02-01 and 03-02). No black boxes.

- **A (prohibitions)**: no allocation, lock, I/O, libm or system call. `check_core_symbols.sh` passes on host and
  target objects (no `memset` after the Task 1 fix). No writable globals; the factory tables are const.
- **B (contracts)**:
  - n = 0 tested (no state change, NULL buffer allowed).
  - Any n works without scratch buffers.
  - Output does not depend on block size (tested).
  - Out-of-range indexes read 12-TET; settings are clamped on the audio side's own copy.
- **C (communication)**: `npiq_tuning_bank` and `npiq_pmod_cfg` are written on the UI side and must reach the
  render through the block-start handover (header and PITCH.md say so). Nothing in core/pitch reads shared state
  by itself.
- **D (numeric)**:
  - The DRIFT lowpasses are driven by noise at every tick, so they never decay into denormals.
  - The vibrato phase wraps.
  - `since` saturates (no wrap) and the tick position is mod 32.

Findings:

```
RT-01 [S3] core/pitch/tuning.c npiq_pitch_inc: a cents value below ~ -127 octaves would give a denormal increment
  that a voice multiplies every sample (run_inc: inc *= ratio).
  Rule: 20 §D (denormals; CORE.md rule 5). Fix applied: clamp to NPIQ_PITCH_INC_MIN = 1e-6 (0.044 Hz); tested.
RT-02 [S3] core/pitch/pmod.c npiq_pmod_set: 6 float divides + sqrt_pos (4 divides), ~250 cycles, not in make cost.
  Rule: 20 §B (no heavy work per block). Fix: contract in PITCH.md and pmod.h: call it when settings change, at a
  block start. The engine plan counts it if it calls it on the render side.
RT-03 [S3] core/pitch/pmod.c npiq_pmod_note: one float divide (glide step) a legato note. Bounded; counted with
  the note path when an engine calls it.
```

Count: S1 0, S2 0, S3 3 (1 fixed, 2 contracts). Black boxes: none. **Verdict: approved with S3.**

## Mutations (13, all caught; harness restores and touches each file)

| # | Mutation | Caught by |
|---|----------|-----------|
| C1 | just degree 4: −1369 → −1368 | AC-1 table check (−13.680 vs −13.686) |
| C2 | degree = note + ref instead of note − ref | AC-2 (23.46 cents off) |
| C3 | A4 constant 440 → 441 | AC-2 (3.93 cents) |
| C4 | degree 0 not forced on user write | AC-3 changed count |
| C5 | one pole instead of two | AC-4 spectrum (13.4 % above 4R) |
| C6 | soft limit returns 1.2 | AC-4 bound (\|drift\| 12 at D = 10) |
| C7 | landing accumulated, not assigned | AC-5 never landed |
| C8 | short glide always jumps | AC-5 (landed at 0, want 44) |
| C9 | vibrato start rounded down | AC-6 (moved at 20 before 44) |
| C10 | jump leaves the old ramp start | AC-5 non-legato first sample |
| C11 | inc ratio twice too steep | AC-7 (170 cents) |
| C12 | legato note does not hold the ramp | AC-5 retarget monotone |
| C13 | lower clamp removed | RT-01 test (extreme cents) |

## Task 3: demo and docs

- `host/pitch_demo.c` plays a test sine probe through `npiq_pmod_run_inc` into `build/pitch/`:
  - `scale_0..3.wav`: C-major up and down, then C-E-G and A-C-E, in tables 0-3;
  - `drift.wav`: D 10/30/60 at 0.3 Hz;
  - `glide.wav`: A2-A3-A2, 2 s;
  - `vibrato.wav`: 25 cents, 5.5 Hz, 600 ms delay, four notes;
  - `expect.json`.
- `tests/check_pitch_wav.py` measures pitch from rising zero crossings with linear interpolation, in pure Python.
  - **D5:** zero crossings instead of the planned FFT peak. One sine at a time makes a period exact to a fraction
    of a sample, which is more precise than parabolic FFT interpolation, and needs no numpy.
  - Results, `make demo-pitch`: 66 segments; scale and glide notes worst **0.005 cent** (limits 1 and 2 cents);
    DRIFT per period worst 60.003 cents in the D = 60 segment (limit D + 2).
  - `make test` runs the scales only (`--short`, 60 segments) on gcc and clang.
- Docs: PITCH.md (new), CORE.md "Pitch", BUDGETS.md "The pitch core, per voice", CHANGELOG 04-01.
- Final runs:
  - `make test`, `make sanitize`, `make target`, `make cost` and `make app-device` all rc 0;
  - core d065e8d6, KIT 8f882216 and UI 9 scenes unchanged;
  - render 3 060.5 / 3 063, SEQ 226.0 / 240;
  - app package built, not installed.

## Checkpoint (AC-9)

2026-12-14: Carlos approved (`make demo-pitch`). Confirmed: the ranges (DRIFT 0–100 cents, glide up to 10 s,
vibrato 0–100 cents with up to 5 s of delay), the reference-note rule, the four authorial tables as 12-TET until he
defines them, and deviations D1–D5.
