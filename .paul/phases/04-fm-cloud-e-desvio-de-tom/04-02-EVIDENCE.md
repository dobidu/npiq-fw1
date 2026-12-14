# 04-02 Evidence

## Task 1: one FM voice

What was built:
- `core/voice/fm.{h,c}`:
  - 4 sine operators and the 8 algorithms. The table lives in fm.c and the test's own copy, and docs/FM.md
    will get the same.
  - Feedback on operator 4, as the mean of its last two outputs.
  - An envelope per operator on npiq_pmod's 32-sample tick.
  - One `npiq_pmod` per voice.
- The pool (Task 2's API) was written alongside, because the single-voice tests drive it with one voice. Its own
  tests (stealing, mono) belong to Task 2.

`tests/test_fm.c` (816 checks, gcc = clang, fm hash `c66bf9ee`):

| AC | Measured |
|----|----------|
| AC-1 graphs | The voice's sine error is e = 0.00109. The bound is e plus the downstream phase error, 2π × index × e per stage, at levels 80 and 99. Every algorithm stays within it. At level 80 the worst is 0.0040 (bound 0.0050, alg 0); at level 99 the 4-stack reaches 1.74 (bound 2.35). **The polynomial sine's error is amplified through deep stacks at full index; this weighs on Task 2's sine choice.** Carriers found by sound alone: 0x1 ×4, 0x5, 0x7, 0x7, 0xF, giving counts 1, 1, 1, 1, 2, 3, 3, 4; a modulator alone is exactly silent |
| AC-2 pitch | Tables 0–3 and a user table, notes 12..120 every 7: worst **0.051 cent** (limit 1). AC-08: +37 cents on E measures 37 ± 1. Ratio and detune (coarse 0/1/2/7 × fine 0/50/99 × detune −50/0/+50): worst **0.009 cent** (limit 0.1) |
| AC-3 envelopes | Attack 1 ms to 10 s reaches full within 33 samples. Decay to sustain 0/50/80 is within 0.5 dB at D + 32 and not before D − 33. Release reaches −60 dB at R ± 32, and 0 after. The step is constant within a tick. No value below 1e-20 other than 0, no subnormals. Velocity follows −(s/7)·40·(127−vel)/126 dB within 1e-4, so s 7 at velocity 1 gives −40 dB. **Onset exact to the sample** at 51 tick phases: with attack 0 the first sample is nonzero; with an attack it is 0 at the note's sample and rising from the next |
| AC-4 feedback | 8 algorithms × feedback 0..7 × notes 0..127 every 3: finite, peak 1.00000 (bound 1.0011); 10 s at feedback 7 on notes 24, 60, 96. Energy above Fs/4 at feedback 7: **−39.7 dB** (note 24), **−31.0 dB** (note 48), against −2.6 / −2.4 dB without the mean |
| AC-6 (voice) | Bit-identical at blocks 1, 7, 64, 128, 1 000 and random against 256, poly and mono, 1 and 6 voices. n = 0 leaves the pool byte-identical. The render adds into the buffer; an idle pool writes nothing |

### Deviations during Task 1

- **D1, feedback depth.** The plan had NPIQ_FM_FB_TURNS = INDEX_MAX / 4 = 0.5 turn (π rad) at k = 7. Measured: at
  0.5 turn the averaged feedback is noise (−1.6 dB above Fs/4), and so is the unaveraged one (−6 dB).
  Scanning β with the mean of two: clean up to 0.30 turn (−39.8 / −31.1 dB at notes 24 / 48), chaotic from 0.35.
  Without the mean it breaks at 0.20. So k = 7 is now **0.3 turn (1.9 rad)**, written as a measured constant in fm.h.
- **D2, envelope state independent of the split.** The first version accumulated `e += k·de` per segment and
  recomputed `m = g·e`, so the output depended on block size (AC-6 failed at every size). Now each operator's
  multiplier `m` is carried sample by sample in the voice, and `e` is a formula from the ramp's start
  (`e0 + (j − j0)·de`), the same at any split.
- **D3, render API as an event array.** The plan names note_on, note_off and all_off calls with offsets. The pool
  takes them as `npiq_fm_event` entries (offset, type, note, vel) in `npiq_fm_render`, the KIT's shape, with the
  same contract: in order, at most NPIQ_FM_EV_MAX, bad ones counted.
- **Target builds.** On JieLi clang, three loops became `memset`, and on gcc the held-stack shifts became `memmove`.
  All are written through volatile pointers, as tuning.c does.

Sizes on the target: `npiq_fm_voice` **432 B**, `npiq_fm` **2 896 B** (bound 4 096). fm.o has **.text 9 682 B**: the
8 algorithm loops are each specialised. RAM code is 18.4 of 24 KiB today, so if the FM render must run from RAM
(04-03), 9.7 KB does not fit as is. This goes to the checkpoint.

Runs: make test (gcc and clang, all goldens unchanged, fm hash equal), make sanitize, make target (symbols clean),
all rc 0.

## Task 2: aliasing audit (/aliasing-auditor)

**Classification.** Sine phase modulation is a smooth nonlinearity with an unbounded spectrum: Bessel sidebands at
f_c ± k f_m, significant out to about (β + 1) f_m (Carson). Stacked operators compound: a modulator's own band is
already widened by what modulates it. Feedback (operator 4 on itself) is a nonlinear loop. Its tone is saw-like, with
harmonics falling as about 1/k and no hard edge. There are no discontinuities, so PolyBLEP and ADAA do not apply.
The levers are the index, or oversampling. Oversampling the whole voice 2× would double the 150 cycles/frame.

**Method.** `make alias-fm`: host/fm_tone renders the voice itself (1.5 s steady tone; no DRIFT, no vibrato;
sustain 99). Then tools/alias/fm_aliasing.py:
- windows 65 536 samples with Blackman-Harris;
- marks bins within 6 of each k·f0 below Nyquist as harmonic, the rest of 20 Hz–20 kHz as alias. With integer ratios,
  all unfolded FM energy is harmonic.

Metrics:
- SAR: harmonic power over non-harmonic power, in dB;
- A2k: the largest alias bin below 2 kHz, relative to the largest harmonic;
- N60: alias bins above −60 dB.

The floor, checked with four unmodulated sines, is SAR 88–96 dB. The plan's cases:
- feedback 0/4/7 on algorithms 0 and 7, all operators at ratio 1 and level 99;
- the 2-operator case (op 2 on op 1) at ratios 1, 7 and 14, notes 36, 60, 84 and 96, modulator level 99.

**Mitigation: the band cap, `patch.bandlimit` (0/1).** At each note, Carson's rule is taken through the graph:
- B_k = f_k + Σ_{j→k} (β_j + 1) B_j, where operator 4's base is (β_fb + 1) f_4.
- One factor s ∈ [0, 1] on every modulation index and on the feedback keeps the widest carrier under 0.45 Fs.
- Every frequency is the note's frequency times a ratio, so B = inc × P(s). `npiq_fm_prepare` tabulates P at
  s = i/16, with the indices at velocity 127; a softer note is capped on the safe side.
- A note does one `pitch_inc`, one divide and a 4-step binary search.

Cost (make cost): **+184 cycles a note** (npiq_fm_voice_note 2 054 → 2 238), **0 a sample**.

Not followed: a glide or vibrato after the note. A key-scaled curve over a fixed breakpoint was rejected because no
single curve fits both ratio 1 (clean to note 84) and ratio 14 (broken from note 60). With the cap off, the output is
bit-identical (fm hash 44c62864); test_bandlimit covers it.

| case | alg | fb | note | ratio | SAR off | SAR cap | A2k off | A2k cap | N60 off | N60 cap |
|---|---|---|---|---|---|---|---|---|---|---|
| fb | 0 | 0 | 36 | 0 | 3.4 | 0 | -16.5 | 73.5 | 4317 | -84.3 |
| fb | 0 | 0 | 60 | 0 | -3.3 | 0 | -11.0 | 89.2 | 11160 | -92.4 |
| fb | 0 | 0 | 84 | 0 | -4.5 | 0 | -11.7 | 88.6 | 11534 | -92.3 |
| fb | 0 | 0 | 96 | 0 | -5.3 | 0 | -11.2 | 95.9 | 11527 | -122.1 |
| fb | 0 | 4 | 36 | 0 | 1.6 | 0 | -4.5 | 73.4 | 7018 | -80.8 |
| fb | 0 | 4 | 60 | 0 | -7.5 | 0 | -4.5 | 89.4 | 17016 | -92.4 |
| fb | 0 | 4 | 84 | 0 | -13.6 | 0 | -5.5 | 88.6 | 17884 | -92.3 |
| fb | 0 | 4 | 96 | 0 | -15.3 | 0 | -4.7 | 95.9 | 16130 | -122.1 |
| fb | 0 | 7 | 36 | 0 | 6.1 | 0 | -30.3 | 74.6 | 24955 | -92.8 |
| fb | 0 | 7 | 60 | 0 | -2.8 | 0 | -9.1 | 85.9 | 28470 | -94.8 |
| fb | 0 | 7 | 84 | 0 | -9.0 | 0 | -9.8 | 88.6 | 28558 | -92.3 |
| fb | 0 | 7 | 96 | 0 | -12.2 | 0 | -8.7 | 95.9 | 29430 | -122.1 |
| fb | 7 | 0 | 36 | 0 | 93.7 | 0 | -97.0 | 93.7 | 0 | -97.0 |
| fb | 7 | 0 | 60 | 0 | 88.8 | 0 | -93.2 | 88.8 | 0 | -93.2 |
| fb | 7 | 0 | 84 | 0 | 88.0 | 0 | -92.3 | 88.0 | 0 | -92.3 |
| fb | 7 | 0 | 96 | 0 | 95.9 | 0 | -122.1 | 95.9 | 0 | -122.1 |
| fb | 7 | 4 | 36 | 0 | 93.7 | 0 | -97.0 | 93.7 | 0 | -97.0 |
| fb | 7 | 4 | 60 | 0 | 88.8 | 0 | -93.2 | 88.8 | 0 | -93.2 |
| fb | 7 | 4 | 84 | 0 | 88.1 | 0 | -92.3 | 88.1 | 0 | -92.3 |
| fb | 7 | 4 | 96 | 0 | 95.9 | 0 | -122.1 | 95.9 | 0 | -122.1 |
| fb | 7 | 7 | 36 | 0 | 75.0 | 0 | -97.0 | 75.0 | 0 | -97.0 |
| fb | 7 | 7 | 60 | 0 | 62.4 | 0 | -93.2 | 62.4 | 0 | -93.2 |
| fb | 7 | 7 | 84 | 0 | 45.6 | 0 | -85.0 | 45.6 | 17 | -85.0 |
| fb | 7 | 7 | 96 | 0 | 37.5 | 0 | -70.0 | 37.5 | 17 | -70.0 |
| ratio | 0 | 0 | 36 | 1 | 85.3 | 1 | -84.5 | 85.3 | 0 | -84.5 |
| ratio | 0 | 0 | 60 | 1 | 89.9 | 1 | -95.8 | 89.9 | 0 | -95.8 |
| ratio | 0 | 0 | 84 | 1 | 88.3 | 1 | -95.1 | 89.7 | 0 | -96.4 |
| ratio | 0 | 0 | 96 | 1 | 3.8 | 1 | -59.7 | 90.3 | 56 | -131.2 |
| ratio | 0 | 0 | 36 | 7 | 71.2 | 7 | -81.3 | 71.2 | 0 | -81.3 |
| ratio | 0 | 0 | 60 | 7 | 14.9 | 7 | -85.4 | 91.0 | 72 | -99.2 |
| ratio | 0 | 0 | 84 | 7 | -7.6 | 7 | 2.3 | 88.0 | 193 | -92.3 |
| ratio | 0 | 0 | 96 | 7 | -11.1 | 7 | 3.0 | 95.9 | 256 | -122.1 |
| ratio | 0 | 0 | 36 | 14 | 83.5 | 14 | -96.9 | 88.4 | 0 | -93.5 |
| ratio | 0 | 0 | 60 | 14 | -4.0 | 14 | 0.4 | 88.8 | 165 | -93.2 |
| ratio | 0 | 0 | 84 | 14 | -11.1 | 14 | 3.9 | 88.0 | 257 | -92.3 |
| ratio | 0 | 0 | 96 | 14 | -15.9 | 14 | 3.2 | 95.9 | 266 | -122.1 |

Reading:
- **Off, the voice aliases badly wherever the index is high relative to the room above the note.** That includes:
  - the full-index 4-operator stack at every note (SAR −15 to +6 dB, aliases −5 to −30 dB below 2 kHz);
  - ratio 7 from note 84 (SAR −7.6 dB);
  - ratio 14 from note 60 (SAR −4.0 dB);
  - ratio 1 at note 96 (3.8 dB).
- **Capped, every one of those case families measures SAR ≥ 73 dB and A2k ≤ −80 dB**, and so does feedback in the
  stack (alg 0 fb 7: 74.6–95.9).
- **Residual: operator 4 as a carrier with feedback 7** (alg 7): 62.4 dB at note 60, 45.6 dB at 84, 37.5 dB at 96
  (A2k −85 / −70 dB). Carson's rule does not bound the saw-like 1/k series, so the cap leaves it alone. Capping it
  would take a curve fitted to the measured spectrum.
- **What the cap costs musically:** high notes on bright patches get duller, down to a plain sine when nothing
  fits. Sixteen steps of s are coarse, so the cap can sit up to 1/16 lower than needed.

**For Carlos at the checkpoint:**
1. Whether `bandlimit` is on by default. Recommended: on.
2. Whether the feedback residual (alg 7 fb 7, ≥ note 84) is acceptable as is, or the feedback should get its own
   key curve. That would be a fitted curve, cost 0 a sample.

Sources: Carson's bandwidth rule (J. R. Carson, 1922); Chowning, "The synthesis of complex audio spectra by means of
frequency modulation", JAES 21(7), 1973 (the FM spectrum). The method follows the skill (BH window, SAR, A2k), except
that tones come from the voice at musical notes, not from a sweep of pure input tones, since the voice has no audio
input.

## Task 2: RT safety review (/rt-safety-reviewer)

**Scope.** core/voice/fm.c and fm_sine.c on JieLi clang 4.0.1, single core, rendered in the DMA half-buffer
interrupt.

Audio-path entries:
- npiq_fm_render (calling apply → poly_on, poly_off, mono_on, mono_off → npiq_fm_voice_note, npiq_fm_voice_release,
  npiq_fm_voice_kill; and run_all → npiq_fm_voice_run → env_tick, alg0–7, out_fade, out_add, tail_run);
- npiq_fm_set_patch (→ npiq_fm_prepare, npiq_pmod_set, npiq_fm_all_off);
- npiq_fm_all_off.

Set-up only: npiq_fm_init, npiq_fm_patch_clamp, npiq_fm_voice_init.

**Call graph out of fm.o** (`nm -u` of the target object): npiq_fm_sine (const table), npiq_pitch_cents,
npiq_pitch_inc, npiq_tuning_get, npiq_pmod_run_inc, npiq_pmod_note, npiq_pmod_set, npiq_pmod_init,
npiq_pmod_cfg_clamp. All of these were reviewed in 04-01 (approved). There are no black boxes and no libc or libm.
check_core_symbols passes, so there is no memset, memmove, malloc or double helper.

**A. Forbidden calls.** No allocation, lock, wait, I/O, printf or OS call anywhere in the graph. Every loop is
bounded:
- n samples;
- 9 + E segments;
- ≤ 6 voices;
- ≤ 8 held notes;
- 4 operators;
- nev, capped at NPIQ_FM_EV_MAX before the loop;
- a 4-step binary search.

Worst-case time is the make cost model (tools/cost/fm_cost.py).

**B. Contracts.**
- n = 0 runs no voice; every event is refused (offset ≥ n) and nothing is written. test_blocks checks the pool is
  byte-identical.
- Any n works, and output is bit-identical across block sizes (AC-6).
- The render adds into `out` and never overwrites it.
- Events are applied in order; a late one is counted (`late`); over EV_MAX are counted (`refused`).
- Bad notes and velocities are counted, never indexed.

**C. Shared data.**
- RT-01 [S3] core/voice/fm.h (npiq_fm_set_patch contract): `npiq_fm_prepare` rewrites `fm->prep` (~200 B) and
  `fm->patch`, while `note_cents` reads `patch->table` and `patch->ref`, and `apply` reads `fm->mode`. If the UI
  calls set_patch while a render is running, a note could take a half-written `prep`.
  - Rule: 20 §C1 (state shared with another thread needs a lock-free hand-off; Bencina 2011, "Real-time audio
    programming 101").
  - Fix: set_patch, like note_on and note_off, runs only in the render context. The engine (04-03) takes a patch
    change from its command queue and calls it between blocks. The UI edits its own copy of the patch and posts it;
    the pool never reads a patch the UI is writing. Written into fm.h's API comment; 04-03 must honour it.
- RT-02 [S3] npiq_fm_set_patch costs npiq_fm_prepare: 16 exp2, 12 divides and, with bandlimit, 17 × band_of. That's
  a few thousand cycles, inside the render.
  - Rule: 20 §B (a bounded, predictable cost per block).
  - Fix: 04-03 bounds patch changes to at most one a block and counts that in the engine's cost, or keeps the
    prepare on the UI side and swaps a ready prep pointer. To decide in 04-03; noted in docs/FM.md.

**D. Numerical.**
- Envelopes: below 1e-20 → 0 (AC-3). The smallest multiplier is about 1e-26, still normal.
- The crossfade weight sums to exactly 1.0 (32 × 2⁻⁵), so the tail term is exactly 0 at the end.
- Feedback history is bounded by g₄ ≤ 1. No IIR states.
- test_envelopes and test_feedback check for subnormals and non-finite values on every sample.
- Float→int in fm_sin: |argument| < 10⁶ table units. The step a sample is ≤ NPIQ_PITCH_INC_MAX 0.45 × ratio ≤ 63.5
  × 1 024, the phase wraps every 32 samples, and |modulation| ≤ (3 × 2 + 0.3) × 1 024. That is well inside int32,
  so the conversion is never undefined.
- No memset or big re-initialisation on the path: npiq_fm_init's volatile loops are set-up only.
- Stack: frames ≤ 76 B a level (alg7); the deepest path is render → run_all → voice_run → alg/pmod. The
  irq_stack is 7 936 B.

**Tests already in place:** host sanitizers (ASan/UBSan, make sanitize); the symbol check on the target object; the
10 000-event random pool against a reference model; NaN and subnormal sweeps.

**Count:** S1 0, S2 0, S3 2. Black boxes: none. **Verdict: approved with S3.** Both S3 items are contracts for the
engine in 04-03.

## Task 2: pool, sine method, cost, mutations

**Pool (AC-5, AC-6).** test_fm checks the following (940 checks, gcc = clang, fm hash 44c62864):
- 10 000 random events at each voice count 1..6, with short and long releases, against a reference model of the
  allocation rule: voice, note, gate and start counter after every event; stray, refused and count totals.
- Steal step at most 0.70 of the derived bound (step_new + 2·peak/32).
- Same tick phase means a bit-identical attack.
- A retrigger keeps one voice.
- Mono: legato keeps envelope and phases; a released top note glides back; the last release releases; 9 notes drop
  the oldest, and its off counts as stray; the stack unwinds; a fresh note crossfades.
- A mode switch fades all voices (step bounded, silent after 32 samples).
- Out-of-order events counted as late; more than EV_MAX refused; the voice count clamped.
- Blocks 1/7/64/128/1 000/random are bit-identical against 256, in poly and mono, with 1 and 6 voices.

**Sine method (AC-7).** Both were measured on the same voice structure:

| method | max error | worst harmonic | voice, cycles/frame (make cost) | memory |
|---|---|---|---|---|
| npiq_sin_pi (polynomial) | 1.09e-3 | −63.5 dB | 216.7 | 0 |
| table, 1 024 points, linear | 3.8e-5 (6e-6 for x ≥ 0) | −120.4 dB | 190.3 | 4 100 B rodata |

The table is both cheaper and about 30× more accurate, so it is kept. At full index, the polynomial's error through
the 4-stack reached 1.74 against the double reference; the table's reaches 0.0099. The table is read from XIP
flash on the device, and cache misses are not in the model, so **the M0 calibration must check it**.

**Cost reduction after the table.**
- Phases in table units, with modulator gains pre-scaled.
- Steps held a tick. This is block-independent: taken at the tick's first sample, or at a note's sample after a
  note (`fresh`).
- `-0.0f` for no modulation.
- Patch-only values prepared once, not per note (note 3 584 → 2 054 cycles).
- Every loop of the voice moved into its own out-of-line function, so tools/cost/fm_cost.py composes exact per-call
  and per-sample parts. This also fixed the model's over-count of the crossfade.
- target_cost.py learned clang's jump tables (`.GJT*` labels, `tbb`/`tbh`), with 3 unit tests; all other
  estimates unchanged.

`make cost` now (FM_EVENTS = NPIQ_FM_EV_MAX = 12):

| part | cycles |
|---|---|
| worst algorithm (alg7, 4 carriers) | 102 a call + 96 a sample (alg0 79, alg1 80, alg2 80, alg3 84, alg4 83, alg5 86, alg6 83) |
| pitch modulation, a call (one tick) | 587 |
| envelope tick, a call | 414 |
| voice_run's own, 9 segments | 1 560 |
| one more segment (an event's cut), a voice | 1 633 |
| a note (band cap included) | 2 238 |
| an event (apply + the costliest handler: mono_off) | 3 422 |

| | cycles/frame | ×2 | NPIQ_CYC_FM |
|---|---|---|---|
| one voice | 150.0 | 300.1 | 230 |
| V voices, no events | 151.6 / 301.7 / 451.8 / 601.8 / 751.9 / 902.0 (V = 1..6) | 303 … 1 804 | |
| V voices, 12 events a block | 390.5 / 617.5 / 844.6 / 1 071.7 / 1 298.8 / 1 525.9 | 781 … 3 052 | |

**Voices that fit 230 ×2: none.** This is the checkpoint's question (Task 4).

Sizes on the target: npiq_fm_voice 452 B; npiq_fm 3 280 B (bound 4 096); fm.o .text 10 182 B; fm_sine.o rodata
4 100 B.

**Mutations (AC-8).** tests/mutate_fm.py: **14 of 14 caught.**
- carrier mask
- crossfade step
- held-stack shift
- late counter
- band cap's step
- sine slope
- feedback mean
- velocity curve
- fresh step after a note
- output overwrite
- velocity 0 accepted
- poly stray counter
- steal choice
- envelope formula

The first run missed two, the fresh step and the envelope off by one sample. test_note_state now pins both: the
phase step right after a mid-tick note, and the stored envelope after n samples equal to n × the attack's step.

### Deviations in Task 2
- **D4, sine method.** The table replaces the polynomial, as measured above; this is the plan's own comparison.
- **D5, pitch held a tick.** Each operator's phase step is constant within a 32-sample tick, so the pitch
  modulation's own ramp inside a tick is dropped. Steady pitch is exact (AC-2 worst 0.051 cent). A glide or vibrato
  moves in steps of a tick, and the phase stays continuous.
- **D6, out-of-line structure.** Done for the cost model; the output is bit-identical (hash unchanged).
- **D7, the band cap (`patch.bandlimit`).** The aliasing mitigation, off by default until Carlos decides.
- **D8, tool changes.** target_cost.py (jump tables) and new fm_cost.py, fm_tone.c, fm_aliasing.py, mutate_fm.py
  and gen_fm_sine.py, all beyond the plan's file list.

## Task 3: demo, WAV check, docs, final runs

**AC-9.** `make demo-fm` writes 7 WAVs into build/fm/:
- algos (8 algorithms on C3), bass, bell (inharmonic), lead (mono-legato, 300 ms glide, delayed vibrato), chord
  (just table, DRIFT 15 cents), fb (0 → 7) and alias (C4–C7, without and then with the band cap);
- each opens with a lone-carrier probe on the file's root note and table.

tests/check_fm_wav.py (pure Python) reports: **fm wav ok: 7 files, probes worst 0.006 cents, 32 sound segments.**
No clipping; fm_demo itself also refuses to write a non-finite or full-scale sample. `make test` runs the probes on
gcc and clang: 0.006 cents.
- D9: `fb.wav` starts a new note at each feedback step, because a patch reaches a voice at its next note.
- D10: `alias.wav` was added beyond the plan's list, for listening to the checkpoint's band-cap question.

Docs:
- docs/FM.md (new): settings, graphs, feedback, the tick, play modes and stealing, events, sine, aliasing, cost
  and RAM, demos;
- docs/CORE.md: "FM voice" section, the render contract and the two RT rules for 04-03;
- docs/BUDGETS.md: "The FM voice (04-02)", V = 1..6 at E = 0 and 12 (check_budget_doc: 35 rows match, no line
  moved);
- CHANGELOG: 04-02 entry.

Final runs (2026-12-14), all rc 0:
- make test: core golden d065e8d6… gcc = clang; fm hash 44c62864 gcc = clang; KIT and UI goldens unchanged;
- make sanitize;
- make target;
- make cost;
- make app-device: package app/npiq/build/npiq.fwsc, 616 895 B. **Built only, not installed** (M0 gate).
