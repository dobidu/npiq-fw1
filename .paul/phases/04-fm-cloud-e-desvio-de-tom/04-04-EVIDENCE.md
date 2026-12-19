# 04-04 EVIDENCE: the CLOUD voice, cost and aliasing on the host

## Task 1: the voice and pool, tested and heard (commit 3f6219e)

### Goldens

`make test` (gcc and clang) after the voice went in. Nothing old was regenerated.

| Golden | Hash | Status |
|---|---|---|
| core fixture | d065e8d6… | unchanged |
| KIT beat | 8f882216… | unchanged |
| UI | 9 scenes | unchanged |
| fm_beat | 0e87274d… | unchanged, at every block size |
| fm hash | aeb52a04 | unchanged, gcc = clang |
| **cloud hash** (new) | 1ef39b7c | `tests/test_cloud.c`, gcc = clang |
| **cloud_demo** (new) | 13d70573eb16be82… | `cloud_demo --short`, golden.wav (10 s), gcc = clang |

### Tests (`tests/test_cloud.c`: 1 061 081 checks, 0 failed; also under the sanitizers)

| AC | test | measured |
|---|---|---|
| AC-1 | `test_unison_pitch` | worst 0.0161 cents from TUNING's pitch (notes 36..100, tables 0–3 and a user table); limit ±1 cent |
| AC-1 | `test_spread`, `test_in_phase` | spread −S/2..+S/2 exact; N oscillators in phase = N × one within 2e-5 |
| AC-1 | `test_phase` | free-running phases from the seed; `phase_reset` gives phase 0 |
| AC-2 | `test_drift` | peak 30.00 of 30 cents, RMS 17.49; pairwise \|r\| ≤ 0.155 (limit 0.35); DRIFT 0 = AC-1's pitch; same seed = same walk |
| AC-3 | `test_tables` | every table within 1e-6 of its Fourier sum; the table chosen for every step is ⌊−log2 c⌋ − 1, clamped |
| AC-4 | `test_tan` | `npiq_tan_pi` worst relative error 3.83e-6 over [0, 0.49] (limit 1e-5) |
| AC-4 | `test_svf_response` | 5 cutoffs × 3 k: worst 0.00084 dB from the analytic TPT response (tolerance 0.01 dB); peak gain 20.00 (26.0 dB); the cutoff clamps at [20 Hz, 0.45 Fs] |
| AC-4 | `test_svf_bounded` | Q 20, 60 s of noise: peak 8.6; 60 s of silence: state 0, none subnormal (fpclassify on every word) |
| AC-4 | `test_factory_sound` | 4 voices at Q 20, 60 s: peak 19.91, then exact silence, no subnormal state |
| AC-4 | `test_onset` | attack 0: first non-zero sample at the note's offset |
| AC-4 | `test_declick` | retrigger and steal: no step over the bound; all_off fades in 32 samples |
| AC-4 | `test_steal` | order: same note, idle, quietest in release, oldest held |
| AC-4 | `test_velocity`, `test_glide` | the FM's curve; a voice glides from its own last note |
| AC-5 | `test_blocks`, `test_contract` | bit-identical at blocks 1, 7, 64, 128, 256, 1 000, random; n = 0; invalid, late and stray events counted |

### Heard (`make demo-cloud`)

8 files in build/cloud: chord_saw, chord_pulse, spread (0 → 50 cents), drift (0 vs 30), filter (sweep with
resonance), slow (long attack and release), glide, methods (table vs PolyBLEP). `check_cloud_wav.py`: no clipping,
pitch probes worst 0.004 cents, 23 sound segments. Demo gains came down before the golden was recorded (golden 0.15
→ 0.1, filter 0.08 → 0.06; golden.wav had peaked at 0.983).

### Deviations

- **D1, DRIFT per oscillator.** A walk an oscillator with the voice pmod's coefficients (two one-poles and a soft
  limit), not a full `npiq_pmod` an oscillator. The glide and vibrato are the note's; four pmods a voice would cost
  four pmod ticks. The voice's pmod runs with DRIFT 0.
- **D2, static names.** Every static in cloud.c is prefixed `cl_`: `make cost`'s parser keys on function names, and
  fm.c's statics of the same name (`seg_fade` …) mixed the two files. No behaviour change (hash and golden equal).
- **D3, docs/CLOUD.md** moved from Task 1 to Task 2, with the measured numbers.

## Task 2: cost, aliasing, RAM code, RT, mutations

### Cost (`make cost`, `tools/cost/cloud_cost.py`; reports, does not gate)

The KIT + SEQ path **3 060.9** of 3 063 and the FM part **989.1** (pool 846.8, engine 142.3) are unchanged.

Worst case as the plan defines it: all V voices sounding at N oscillators, pulse, DRIFT on, a filter update every
tick, 12 events each a steal. Cycles a frame at × 2 against `NPIQ_CYC_CLOUD` = 170:

| | N = 1 | N = 2 | N = 3 | N = 4 |
|---|---|---|---|---|
| table V = 1 | 456.6 | 586.7 | 716.8 | 846.8 |
| table V = 2 | 705.0 | **948.0** | 1 191.0 | 1 433.9 |
| table V = 3 | 953.4 | 1 309.3 | 1 665.2 | 2 021.1 |
| table V = 4 | 1 201.7 | 1 670.5 | 2 139.4 | 2 608.2 |
| blep V = 1 | 476.9 | 627.3 | 777.6 | 928.0 |
| blep V = 2 | 746.9 | **1 031.7** | 1 316.6 | 1 601.4 |
| blep V = 4 | 1 286.8 | 1 840.7 | 2 394.5 | 2 948.4 |

One voice, no events, × 2: table saw N = 1 160.0 (the only figure under 170), N = 2 217.7, N = 4 333.1; table
pulse N = 1 207.3 … N = 4 522.4; blep saw 177.8 … 404.2; blep pulse 230.2 … 614.1.

**Stop rule (AC-6):** no V ≥ 2 with N ≥ 2 fits 170 at × 2. The checkpoint gets the numbers.

**The cost round (one).**

| step | before | after | output |
|---|---|---|---|
| crossfade state in locals, one bound a call (`cl_tail_run`, `cl_out_fade`) | XF 882; V2 N2 worst 974.7 | XF 638; V2 N2 worst 948.0 | bit-identical (hash 1ef39b7c, golden 13d70573…) |

Looked at and left: the kernels are already lean on the target (table saw 19 instructions a sample, the filter 20;
`objdump` of cloud.o). What is left is the work itself.

**Where the cycles are** (V = 2, N = 2, table pulse, worst case, × 2): 4 oscillators ≈ 344, 2 filters 80, ticks
≈ 118, the render's own code ≈ 84, 12 steals 322.4.

**Sources of cycles for the checkpoint** (not applied):
- saw only, or pulse as a cheaper kernel: a saw halves the oscillators' share (pulse is two table reads);
- fewer steals a block: the engine could cap CLOUD note-ons a chunk below 12 (each steal ≈ 27 a frame at × 2);
- skip silent oscillators and voices: lowers the typical cost, not the worst case (the plan forbids counting it);
- a shared filter tick every 2 ticks: about 25 a voice at × 2, audible on fast filter envelopes;
- the line itself (`NPIQ_CYC_CLOUD` 170): only Carlos moves it.

### Aliasing (`make alias-cloud`, /aliasing-auditor)

**Classification** (13 §1): the oscillators are discontinuities in the signal (saw and pulse steps). The filter is
linear and the voice has no non-linearity, so neither ADAA nor oversampling applies; the choice is between
band-limited synthesis methods (13 §3, §8: PolyBLEP vs mip-mapped tables).

**Measurement:** `host/cloud_tone.c` renders the voice itself (one oscillator, no DRIFT, filter as asked) to raw
float; `tools/alias/cloud_aliasing.py` (numpy): Blackman-Harris window, 65 536 samples; bins within 6 of a harmonic
k·f0 are harmonic; the rest of 20 Hz–16 kHz is alias. SAR = harmonic / non-harmonic power; AMAX = the largest
alias bin, dB re the fundamental; A2k = the largest alias bin under 2 kHz.

Deviation from the skill's method: no pure-tone or exponential-sweep input (the module is an oscillator, not an
effect); instead 13 notes from 24 to 96 every 6 semitones, at Fs = 44 117.647 Hz only (the FM-1's rate).

**Threshold (fixed in AC-3 before measuring):** SAR ≥ 60 dB and AMAX ≤ −70 dB, filter open, notes ≤ 96, saw and
pulse 50 %, one oscillator.

| method | wave | worst SAR | worst AMAX | worst A2k | notes failing |
|---|---|---|---|---|---|
| table | saw | 74.5 dB (note 24) | −89.1 dB | −91.4 dB | 0 of 13 |
| table | pulse | 76.1 dB | −89.2 dB | −91.4 dB | 0 of 13 |
| PolyBLEP | saw | 43.8 dB (note 96) | −47.8 dB | −82.3 dB | 9 of 13 (48 and up) |
| PolyBLEP | pulse | 46.6 dB | −47.8 dB | −85.7 dB | 9 of 13 (48 and up) |

PolyBLEP (2-point) falls about 1.6 dB of SAR a half-octave; at note 96 its strongest alias is −47.8 dB, audible.

Beyond the threshold (reported):
- Pulse 10 % / 90 %, notes 60, 84, 96: table SAR ≥ 78.3 dB, AMAX ≤ −80.6 dB; PolyBLEP SAR 37.3–51.2 dB.
- Resonance peak (cutoff 8.4 kHz, Q 20): table SAR ≥ 70.2 dB; AMAX −66.5 dB (saw, note 72), −67.1 dB (saw, note 96):
  an alias near the peak is raised up to 26 dB by the filter; pulse −74.1 dB or better. PolyBLEP SAR 29.1–44.6 dB.
- Table switches, 2 cents under and over each table's top (t = 1..8): SAR ≥ 68.8 dB (table 1 over, 11 kHz, 2
  harmonics); level jump at most 0.04 dB.
- Glide 60 → 108 over 2 s (5 switches): largest change of a 2 048-sample RMS between 256-sample hops 0.17 dB, the
  same for PolyBLEP (which has no switches): no step at the switches.

**Choice rule:** the cheapest method that passes. Only the table passes, and it is also cheaper (V = 2, N = 2 worst
case 948.0 vs 1 031.7). **Table wins.** PolyBLEP stays behind the switch until Carlos confirms (Task 3).

**Pending:** the resonance peak's −66.5 dB is under the 70 dB figure, outside the threshold's conditions (filter
open). A lower K_t (fewer harmonics near 16 kHz) would move it; not needed by the threshold. The table rodata is read
from XIP flash: cache misses are a cost, not an aliasing, item [M0].

### RAM code (AC-7)

`cloud_cost.py` follows calls and tail jumps from `npiq_cloud_render`, `npiq_cloud_set_patch` and
`npiq_cloud_all_off` on the target build:

| | functions | .text |
|---|---|---|
| cloud.c's own (both methods' kernels included) | 36 | **6 282 B** |
| shared, already RAM code for the FM (pmod, pitch, tuning) | 8 | 1 326 B |
| left under `NPIQ_RAM_RAMCODE` after 04-03 | | **3 304 B** |

Over by 2 978 B. Removing PolyBLEP (its 4 kernels and their dispatch) takes part of it; the checkpoint gets the
figure. The app is unchanged: cloud.c is not in core_unit.c, `make app-device` builds (not installed) with RAM code
29 464 B as in 04-03.

### RT review (/rt-safety-reviewer)

Entry point: the audio interrupt (bare metal, one core, pi32v2). Graph from `npiq_cloud_render`:
`cl_apply` → `cl_note_on` (`cl_pick`, `cl_voice_note` → `npiq_pmod_note`, `npiq_pitch_cents`, `npiq_tuning_get`,
`cl_env_start`), `cl_note_off` (`cl_voice_release`), `npiq_cloud_all_off` (`cl_voice_kill`); `cl_run_all` →
`cl_voice_run` → `cl_env_tick`, `cl_drift_tick`, `npiq_pmod_hold` (`hold_tick`, `tick`), `cl_osc_steps`,
`cl_flt_tick` (`npiq_pitch_inc`, `npiq_cloud_svf_set`), `cl_osc_all` (`cl_osc_set`, `cl_osc_add`, the 8 kernels),
`npiq_cloud_svf_run`, `cl_seg_fade` (`cl_z_zero`, `cl_out_fade`), `cl_tail_run`. Plus `npiq_cloud_set_patch`
(`npiq_cloud_prepare`, `npiq_pmod_set`) and `npiq_cloud_set_method`.

Section A (forbidden): no allocation, lock, wait, I/O, printf or OS call anywhere in the graph;
`check_core_symbols` finds no libc or libm symbol in core/ on host and target. Every loop has a constant or
argument bound (V, N, n, nev ≤ 12, the 32-sample tick). No writable globals.

Section B (contract): n = 0 renders nothing (every event refused, counted); `out` is `restrict` and the kernels
write through `restrict` pointers; more than 12 events: the extra counted as refused; offsets past n refused, out of
order counted as late and applied at the current sample; any block size gives the same output (tested).

Section C (communication): none. The pool has no shared state; the patch and method are handed in from the render
context (RT-01).

Section D (numeric): no FTZ on the pi32v2 (unverified, deferred). The filter state and envelopes are flushed below
1e-20 once a tick; DRIFT walks are driven by noise at a fixed level and never decay; a crossfade ends at exact 0.
Tested: no subnormal state after 60 s of noise then 60 s of silence at Q 20.

```
RT-01 [S3] core/voice/cloud.h:240 — npiq_cloud_set_patch / npiq_cloud_set_method rewrite pool state a note reads
  Rule: 20 §C (one writer; hand-over by the owner's thread), as 04-02 RT-01
  Fix: documented: render context only, between renders (cloud.h, CORE.md "CLOUD voice"); the engine plan hands
  patches over as it does the FM's.
RT-02 [S3] core/voice/cloud.c:724 — npiq_cloud_set_patch runs npiq_cloud_prepare in the render (exp2, divisions)
  Rule: 20 §A (bounded work in the callback), as 04-02 RT-02
  Fix: documented; the engine allows at most one a block and counts it (04-05).
RT-03 [S3] core/voice/cloud_saw.c — 53 KB of tables read from XIP flash in the kernels
  Rule: 20 §D (memory access in the hot path; WCET)
  Fix: none before M0. Cache misses are not in the cost model; the M0 calibration measures them. If they cost too
  much, the small tables (t ≥ 4 are ≤ 1 024 points but the low notes use the big ones) cannot all move to RAM
  (53 KB): a smaller set (fewer, shorter tables) would be the fix.
```

Count: S1 0, S2 0, S3 3. Black boxes: none in core/ (no library code; float operations are pi32v2 FPU instructions
in the disassembly). **Verdict: approved with S3.**

### Mutations (`tests/mutate_cloud.py`)

20 mutants, **20 caught** (by test_cloud, or by the golden where noted):

| mutant | caught by |
|---|---|
| spread sign | test_spread |
| DRIFT seed shared by the oscillators | test_drift, test_phase |
| PolyBLEP residual sign | golden |
| filter g off by an octave | test_svf_response |
| filter k doubled | test_svf_response |
| filter state not floored | test_svf_bounded |
| steal takes the loudest released | test_steal |
| crossfade too short | test_declick |
| late event not counted | test_contract |
| steps only at a note, not at the tick | golden |
| cutoff not clamped at the top | test_svf_response (clamp check added in Task 2) |
| table one octave too rich | test_unison_pitch |
| velocity power bit 2 | test_velocity |
| phase reset always | test_phase |
| svf state sign | 5 tests |
| attack 0 starts silent | test_onset |
| mix gain for 2 oscillators | test_in_phase, test_velocity |
| DRIFT walk not soft-limited | test_drift |
| filter envelope ignored | golden |
| pulse width ignored | golden |

Two tests were added in Task 2 for mutants the first run would have let through: the cutoff clamp
(`test_svf_response`) and the table chosen for each step (`test_unison_pitch`).

### Sizes (target)

`sizeof(npiq_cloud_voice)` 468 B, `sizeof(npiq_cloud)` 2 288 B at V = 4, N = 4: within the 6 976 B left in
`NPIQ_RAM_ENGINE_MAX` (`tests/sizeof_engine.c` checks it). `sizeof(npiq_engine)` 17 600 B, unchanged. cloud.o
.text 7 572 B; the saw tables 53 084 B of rodata against the ≈ 581 KB app slot.

### Verification

All after the Task 2 changes (2026-12-19):
- `make test` (gcc + clang): every golden above ok on both compilers; fm hash aeb52a04 and cloud hash 1ef39b7c agree;
  budget doc ok (35 rows match core/budget.h).
- `make sanitize`: ok.
- `make target`: core symbols ok (16 objects); sizes as above.
- `make cost`: KIT + SEQ 3 060.9, FM 989.1 unchanged; the CLOUD report as above.
- `make app-device`: built, NOT installed; app RAM code 29 464 B in 89 functions, as in 04-03.
- `make alias-cloud`, `python3 tests/mutate_cloud.py`: as above.

## Task 3: checkpoint (Carlos, 2026-12-19)

Presented: the aliasing table, the cost tables, the stop rule, RAM code 6 282 B against 3 304 B, sizes, the RT
verdict, and three recommendations. **Carlos: "aprovado"**, all three:
1. **Method: the table.** PolyBLEP removed from core/.
2. **V = N = 2, provisional** until the M0 calibration, as the FM's. The pool's worst case at × 2, 948.0, is the
   waiver: `make cost` fails if it grows. No line in core/budget.h moves; `NPIQ_CYC_CLOUD` 170 is decided at M0.
3. **RAM code to 04-05**, when the app takes the CLOUD (this plan does not change the app).

## Task 4: the decision applied

Changes:
- `core/voice/cloud.{h,c}`: the PolyBLEP kernels, `npiq_cloud_set_method`, the method field and `idt` removed;
  `NPIQ_CLOUD_VOICES_MAX` and `NPIQ_CLOUD_OSC_MAX` 4 → 2; the mix-gain table to 2 entries.
- `core/voice/cloud_patches.c`: WARM 3 → 2 oscillators, DARK 4 → 2 (spread and the rest unchanged).
- `tests/test_cloud.c`: the method loops gone; sizes from the constants; `test_steal` rewritten for 2 voices (a
  released voice before the oldest held; among released, the quieter; then the oldest held note; a repeated note its
  own voice). The DRIFT correlation has one pair now (r = −0.075).
- `host/cloud_demo.c`: methods.wav → high.wav (saws on C5, C6, C7); the golden without method switches.
- `host/cloud_tone.c`, `tools/alias/cloud_aliasing.py`: table only; the script exits 1 if the threshold fails.
- `tools/cost/cloud_cost.py`: table only; `CLOUD_POOL_WAIVER` 948.0, fails past it.
- `tests/mutate_cloud.py`: the PolyBLEP mutant → "pulse is saw plus saw"; the mix-gain mutant for 2 entries.
- Golden `cloud_demo` re-recorded once: `make golden-cloud GOLDEN_UPDATE=1 REASON="04-04 checkpoint: PolyBLEP
  removed, V = N = 2 (Carlos 2026-12-19)"`: 13d70573… → **03313963aa9c0122…**, gcc = clang (README row added).

Re-run after the removal:

| | before the checkpoint | after |
|---|---|---|
| test_cloud | 1 061 081 checks, hash 1ef39b7c | **532 876 checks, 0 failed, hash 981c5389** (gcc = clang) |
| aliasing, table | SAR ≥ 74.5 dB, AMAX ≤ −89.1 dB | identical, every row; threshold pass |
| worst case V = N = 2, × 2 | 948.0 | **930.3** (≤ 948.0) |
| no events, V = N = 2 | 625.6 | 615.9 |
| RAM code of the render path | 6 282 B, 36 functions | **5 416 B, 32 functions** (to 04-05) |
| sizeof(npiq_cloud), voice | 2 288, 468 B (V = N = 4) | **1 148, 372 B** |
| cloud.o .text | 7 572 B | 6 528 B |
| voice at Q 20, 60 s | 4 voices, peak 19.91 | 2 voices, peak 12.86; exact silence, no subnormal |
| mutations | 20 of 20 | **20 of 20** (against the new golden) |
| demo-cloud | 8 files | 8 files, probes worst 0.004 cents, 20 sound segments |

The KIT + SEQ path 3 060.9 and the FM 989.1 are unchanged; the old goldens (d065e8d6, 8f882216, fm_beat 0e87274d, 9
UI scenes) and the fm hash aeb52a04 unchanged, never regenerated.
