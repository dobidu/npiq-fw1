# 06-01 EVIDENCE: the TAPE engine

Plan: `.paul/phases/06-tape-e-glitch/06-01-PLAN.md` (3d7abf7, audited a2a478d). Skills: /dsp-implementer,
/rt-safety-reviewer (Task 1), /aliasing-auditor (Task 2). Nothing was installed on the FM-1: `make app-device` builds
only.

## Runs (all rc=0)

| run | result |
|---|---|
| `make test` (gcc and clang) | rc=0; `test_tape` 149 checks, 0 failed, both compilers; 26 audio goldens ok; 30 UI scenes ok; the AC-15 wear sweep ok; simulator scripts ok, `tape` among them |
| `make sanitize` | rc=0 |
| `make target` | rc=0; `sizeof(npiq_engine)` 24 532 |
| `make app-device` (built, NOT installed) | rc=0; `.app_ram` 45 444 B, 147 functions all with their RAM callees; image 243 480 B; SRAM free 10 736 B (8 192 kept spare) |
| `make ui-rules` | rc=0 |
| `make cost` | rc=0 (the TAPE part reported, not gated) |
| `make alias-tape` | rc=0; 10 of 25 gated cases over the threshold (below) |
| mutation (all 13 scripts) | 380 of 380 caught (below); after T1, `mutate_tape.py` again 71 of 71 |
| `make demo-tape`, `make demo-app` | rc=0; the stages: len 42 695 (1.935 s), 6 passes, 0 clamps; the 60 s hold: 31 passes, 820 560 clamps (after T1; 819 004 before) |
| `unshare -rn make emu-smoke` | pass (a hint): screen identical to ref_demo.png; audio correlation 1.0000 with host_instrument.wav |

## Goldens: prediction and actual

Prediction (the plan, AC-5, committed in 3d7abf7 before any code): every existing audio golden is bit for bit,
because every scenario's TAPE is empty and the PUMP's fourth amount is 0.

Actual: every one of the 25 older audio goldens is bit for bit, gcc and clang, at every block size its check runs,
with an empty TAPE attached in every instrument mode of `host/render.c`. The 30 UI scenes are unchanged (no scene
added). One new golden, `tests/golden/tape_beat.sha256`
(`host/render --instrument --tape-demo --seconds 10`), checked at blocks 1 7 64 128 256 1000 and random, gcc = clang.
It was written twice within the apply, each with `GOLDEN_UPDATE=1 REASON=...` (tests/golden/README.md): first
b845a2…, then 153015b6… after the seam fix (deviation 3). At the checkpoint, T1 (approved) wrote it a third time:
206757f0… (the forward head at 3). No older golden was regenerated.

## AC-1: the line and the state

- The app owns `static int16_t tape_line[NPIQ_TAPE_LEN]` (262 144 B) and `static npiq_tape tape`; a typedef
  `tape_line_fits` fails the build if the line exceeds `NPIQ_RAM_TAPE`. `npiq_engine_tape_attach` is called once at
  init; `npiq_tape_attach` zeroes the state and the line there (volatile loops, no libc), never in the audio path.
- NULL state, NULL line, or a line shorter than `NPIQ_TAPE_LEN`: returns 0, the engine's pointer stays NULL, the
  render never calls in (`test_attach`).
- `sizeof(npiq_engine)` on the target 24 464 → **24 532** (+68: the TAPE's pointer, the fourth mix channel, the
  fourth PUMP amount, TRACK 4's loop word in `npiq_seq`): **44 B** left of 24 576. `npiq_tape` 1 760 B on the target
  (1 768 on the host), in the app's `.bss`. No `core/budget.h` line moved.

## AC-2: record and overdub

Tested in `tests/test_tape.c`: `first_pass`, `pass_limits`, `overdub`, `clamp`, `punch_out`, `ramps`, `loop_word`,
`cut_and_erase`, `engine_wiring`.
- The tap is after WEAR, before the limiter (mono (L + R) / 2, sanitised, the half-band decimator, the line's scale
  16 384); `s = h·16384·input + old·dub`, dub forced to 0 in the first pass, clamped to ±32 767 and counted,
  truncated toward zero.
- The loop clock is TRACK 4's step 0 as a per-chunk word (`npiq_seq.tape_loop`), not an event; a stop drops a due
  start (`loop_word`).
- First pass: an arm while empty waits for TRACK 4's next loop start; the playback is silent; it ends at the next
  loop start (len = written) or when the line is full. Cut short: len = written, under `NPIQ_TAPE_MIN_LEN` (512)
  empty. After it len is fixed; a longer loop stops the write at len and fades the playback; a shorter one restarts
  early (tested with a tempo change).
- dub and input ramp over the 05-01 mix ramp; 60 s at dub 100 % and input 100 %: 1 202 505 clamps counted, the line
  bounded and finite, the playback peak 2.595.
- Punch out: a disarm mid-pass leaves the rest of the loop as it was.

## AC-3: play, varispeed, reverse

Tested: `alignment`, `glide`, `seam`, `gap`, `reverse`, `split`, `stopped`, `mix_skip`, `empty_bitexact`, `nan`.
- The round trip D: `NPIQ_TAPE_D` = 2.518 predicted, **2.5193** measured on a 300 Hz sine's phase (after T1; the
  click centroid first used read 2.5244 with the head at D, but it is biased by the half-bands' dispersion once the
  head is off D: it read 2.13 with the head at 3, where the phase reads 2.519). With the head at
  `NPIQ_TAPE_HEAD` = 3 (T1) a pass moves the material D − 3 = −0.48 half-rate samples; 11 passes move it −5.290
  (expected −5.302).
- Head gap: G = a chunk's half-rate samples + the taps' span + D; a tap inside the last G written gives exactly 0, a
  positional window (`NPIQ_TAPE_GAP_W` 96) fades the read before it. The zone is two runs (`npiq_tape_seg z[2]`) so
  a restart in the middle of a chunk never depends on the split (deviation 2).
- Glide 20 ms; every head jump crossfaded over `NPIQ_TAPE_XF` (32 half-rate samples). Seam/restart click (2nd
  difference): 141 % 0.00452, reverse 0.00405, against the sine's own 0.00231 and the bound
  0.6 / (2·XF) + 1.5·steady.
- Block split 1, 7, 64, 256, random: bit for bit, gcc = clang, including reversed overdub at 100 % (dub 0 and 100)
  and 141 % (loop equal to the tape and 20 samples longer).
- Empty or stopped: nothing added (`npiq_mix_skip`, the same arithmetic as `npiq_mix_mono` over silence); every older
  golden proves it.

## AC-4: erase and the app

- REC tap with focus TAPE arms or disarms the TAPE (`npiq_engine_tape_arm`), never the notes; REC's light and the
  pictogram show the TAPE's arm while it has the focus (`rec_shown`).
- SOUND page 1 with focus TAPE: KNOB 1–4 speed (25–200), rev (fwd/rev), dub (0–100), input (0–100); labels
  `speed`, `rev`/`fwd`, `dub`, `input` in `ui/strings.h` (≤ 6 letters); taken at the next handover
  (`npiq_pattern_tape_set`). The band still says none (`empty = 1`).
- SEL + EDIT on SOUND with focus TAPE: `npiq_engine_tape_erase` (a counter taken at a call's start; the fade, then
  O(1) empty).
- The settings are TRACK 4's slot, a union with the PITCH block: `sizeof(npiq_track_cfg) == 612` unchanged;
  `npiq_pattern_pitch_set` refuses TRACK 4 (tested). Grep: the engine's `pitch_in` is filled only for
  `NPIQ_TRACK_FM` and `NPIQ_TRACK_CLOUD` (core/engine.c:407, :437); the PITCH screen reads only FM and CLOUD.
- Panic: disarms (`rec_req = 0`), a first pass in progress is cut and kept, the tape survives.
- `app/npiq/tests/tape.txt`: arm, a loop, disarm, speed 50 %, reverse, erase; passes in `make app-test`.

## AC-5: cost, aliasing, RT, mutants

### Cost (`make cost`, cycles/frame ×2, static upper bound)

| | before (a2a478d) | after | change | line |
|---|---|---|---|---|
| TAPE | — | 851.5 | +851.5 | `NPIQ_CYC_TAPE` 100: **851 %** |
| MIX (TRACK 4's mono pass) | 206.2 | 276.8 | +70.6 | `NPIQ_CYC_MIX` 60 (over since 05-01) |
| PUMP (a third TRACK ducked) | 453.1 | 669.6 | +216.5 | `NPIQ_CYC_PUMP` 30 (over since 05-04) |
| KIT + SEQ | 3 061.5 | 3 062.6 | +1.1 | |
| **whole instrument render** | **8 207.6** | **9 347.3** | **+1 139.7** | 4 496: 208 % (reported) |

The TAPE part: `npiq_tape_begin` 178 cycles a block; `npiq_tape_play` 91 132 (its costliest iteration 701 cycles
every half-rate sample); `npiq_tape_rec` 17 572 (119, and the flush); the events of a block (loop start, first-pass end, erase × 2)
105 (103 before T1). To keep those events out of the per-sample path, `tape_loop_start`, `tape_first_end` and `tape_erase_now` are
`NPIQ_NOINLINE` (no behaviour change; every golden bit for bit after it). `render_cost.py` gained `iter_path` and
`tape_part`; MIX and PUMP now count 4 TRACKS (`NPIQ_MIX_TRACKS`).

### Aliasing (`make alias-tape`; docs/ALIASING.md "Phase 6")

Threshold and grid committed before measuring (844405e). R1 (the decimator) passes at 1 / 5 / 10 kHz (SAR 73.6–79.8
dB). R2: 12 kHz leaves −53.2 dBFS (the transition band); 15 and 19 kHz leave nothing over 1 LSB. Over the threshold:

| case | SAR / AMAX | cause |
|---|---|---|
| R3 1 kHz, 5 kHz (6 dB into the clamp) | 38.7 / −42.0; 12.7 / −13.5 | hard clip at Fs/2 |
| P1 5 kHz at 50 % | 27.4 / −27.4 at 8 531 Hz | Hermite image (17 059 · 0.5) |
| P1 5 kHz at 141 % | 26.4 / −26.8 at 1 993 Hz | Hermite image folded (24 053 − 22 059) |
| P1 5 kHz at 200 % | 43.7 / −43.7 at 12 058 Hz | half-band transition |
| P1 10 kHz at 50 % | 3.8 / −3.8 at 6 032 Hz | Hermite image (12 059 · 0.5) |
| P1 10 kHz at 100 %, −100 % | 43.7 / −43.7 at 12 058 Hz | half-band transition |
| P1 10 kHz at 141 %, 200 % | the tone above Fs/4 | varispeed fold |

Found while measuring (reported, not gated): **the forward read at 100 % is a low-pass.** The read head starts at
D = 2.518, so every read at 100 % is at the fraction 0.518: −13.1 dB at 10 kHz, −1.4 dB at 5 kHz (reverse −0.1 and
−0.6). It compounds when the playback is re-recorded. Proposal T1 in ALIASING.md.

### RT review (rt-safety-reviewer; entry: the audio interrupt's `npiq_render`)

Call graph added: `npiq_render` → `npiq_tape_begin` (once a call); `bus_chunk` → `npiq_tape_play`,
`npiq_pump_duck`, `npiq_mix_mono` / `npiq_mix_skip`, `npiq_tape_rec` (once a chunk each); `npiq_tape_play` →
`tape_loop_start`, `tape_first_end`, `tape_erase_now`. All in `core/`, no black boxes. The TAPE's functions are XIP,
reached through `NPIQ_FAR` from RAM code listed in fm1.toml's `ram_code_allow` (`npiq_render`, `bus_chunk`); they
call no RAM function.

- No allocation, lock, I/O, flash or printf. Loops bounded by the chunk (m ≤ `NPIQ_ENGINE_CHUNK`, `wplan` sized
  `NPIQ_TAPE_HCHUNK`) and by 6 (the interpolator's clear). The line's zeroing is in attach only (UI init); erase is
  O(1) (len 0; nothing beyond len is ever read).
- UI → audio: `rec_req` a level (one word), `erase_req` a counter (one word, the render keeps the last seen), the
  settings through the pattern handover (RT-01 of 03-02). Audio → UI: `clamps`, `rec`, `len`, `passes`, `firsts`
  read as words; a torn read is impossible on the 32-bit core.
- NaN/Inf: the tap is sanitised (`tape_san`: NaN → 0, held within ±4), so the decimator's state stays finite; the
  line is int16 (`test_nan`).
- **RT-01 [S3→fixed] the decimator's state and denormals.** `t->dec` (the half-band's all-pass states) decayed
  toward subnormals on a silent bus while armed; the FX flushes its half-bands below 1e-15 once a tick (docs/FX.md)
  and whether the pi32v2 FPU flushes is unknown (docs/CORE.md rule 5). Fixed: `npiq_tape_rec` flushes the six states to 0 below `TAPE_FLOOR` (1e-15) once a call. `test_denormal`: a
  silent bus after a loud one, armed, 200 calls: no subnormal state, all six end at exact 0; a mutant without the
  flush is caught. Every golden bit for bit after it (the line is int16: a state under 1e-15 never reaches it).
- **RT-02 [S3] cost.** The play loop's costliest iteration is 701 cycles a half-rate sample; the TAPE alone is 851 %
  of its line in the static model (above). A contract item for M0's calibration, not a glitch on the host.
- Verdict: **approved with S3**.

### Mutants

`tests/mutate_tape.py`: **71 of 71** caught (70 written in Task 1, one equivalent removed with its reason, the seam
mutant "not scaled by dub" and the decimator flush added). The first full run caught 48 of 70; the 22 misses got
tests (each listed in `test_tape.c` by its mutant's subject): the first pass's limits and cut, the clamp's edges,
the ramps, both zone runs (a reversed overdub at 141 % with the loop 20 samples longer than the tape), the gap and
ahead windows, the speed limits and glide while skipped, the erase fade, the loop word on stop, the setter's clamp,
and the engine wiring (after WEAR and before the limiter, ducked by its own amount, the mix skip).

Every older script, re-anchored where the TAPE's lines moved its text (`mutate_pump.py` the panic's `NPIQ_FAR`,
`mutate_wear.py` and `mutate_scope.py` and `mutate_mix.py` the limiter's neighbours, `bus_chunk`'s new argument) and
with `core/tape/tape.c` added to the ten scripts that link the engine: pump 35/35, wear 27/27, scope 32/32, mix
33/33, engine_pitch 20/20, engine_fm 18/18, engine_cloud 17/17, engine_sound 18/18, fx 43/43, mts 20/20, fm 26/26,
cloud 20/20.

## Deviations

1. **`T_ENGINE_HOST_SLACK`** (tests/t.h, new): on a 64-bit host the engine is 24 648 B (8-byte pointers and their
   holes), over `NPIQ_RAM_ENGINE_MAX`; the host tests' size check allows 128 B there. The line is held exactly on
   the target (`tests/sizeof_engine.c` in `make target`: 24 532).
2. **The zone is two runs**, not one: a restart mid-chunk with an odd loop count lost writes at block 1 vs 256
   (frame ≈ 200 504). Two runs, each aged, fix it; tested.
3. **The seam's weight** replaces a seam crossfade: a step at len → 0 is faded by `1 − seam·(1 − ds/SEAM_W)`, with
   `seam` scaled by dub each pass that writes through the loop start (with dub > 0 the old step persists; `test_gap`
   exposed it). `tape_beat` regenerated with REASON for it.
4. **First-pass cap = the line** (`NPIQ_TAPE_LEN`), not min(TRACK 4's loop / 2, the line): the pass ends at the next
   loop start anyway; the loop's length in frames is not known ahead under a tempo change.
5. **`NPIQ_TAPE_MIN_LEN` 512**: a first pass cut shorter is empty (a click, not a loop).
6. **`NPIQ_TAPE_LEN` is in `core/tape/tape.h`** (= `NPIQ_RAM_TAPE / 2`), not in budget.h.
7. **Two `NPIQ_FAR` calls a chunk** (play and record) plus begin once a call, not one call a chunk: the record must
   come after WEAR, the play before the mix.
8. **XIP moves:** `npiq_seq_stop`, `npiq_kit_silence`, `npiq_pump_panic` moved out of RAM code (called through
   `NPIQ_FAR`, once per stop or panic) so the TAPE's wiring fits `.app_ram` (45 900 → 45 444 of 45 568).
   `npiq_seq_restart` could not move (it calls RAM `npiq_clock_set_bpm`; XIP → RAM relocations are truncated).
9. **`NPIQ_NOINLINE`** on three tape events (for the cost model; no behaviour change).
10. **One equivalent mutant removed** from `mutate_tape.py` ("erase keeps the zone": an erase empties len, so the
    zone is never consulted before the next first pass resets it); a comment says so.
11. **Host files outside Task 1's list:** `host/tape_tone.c` (the aliasing tool's C side), `host/render.c`
    (`--tape-demo`, `--tape-hold`); `host/tape_demo.c` and `host/seq_scenarios.c` were not needed.
12. **The engine test's "hot bus"** uses TRACK 4 at +6 dB with dub 0 (the playback re-recorded, a loop gain over 1)
    to show the tap is before the limiter; at 0 dB with the centre pan the loop converges under the threshold.

## The checkpoint (Carlos, 2026-12-24: "ouvi a demo, aceito as recomendações, pode seguir")

Listened to both demos. Decisions: (1) the cost accepted as reported until M0; (2) **T1 (a)**; (3) T2–T5 accepted;
(4) the deviations, the RAM margins and the three XIP moves approved. No budget line moves.

**T1 applied:**
- `core/tape/tape.h` `NPIQ_TAPE_HEAD` 3u; `tape_start` sets the forward head to it with fraction 0. `NPIQ_TAPE_D`
  stays, as the measured round trip.
- Tests: `test_alignment` measures on a 300 Hz sine's phase (above), `test_passband` (8 kHz through one pass at 100 %:
  −0.00 dB; at the old fraction −4.6 dB), `test_wrap_taps` (a sine periodic in len read at 141 % through len → 0 at
  a fraction: third difference 3.5e-4, the int16 floor; with the first tap unwrapped 1.3e-3). 149 checks, gcc = clang.
- Why `test_wrap_taps`: with the head on integers, the mutant "first tap not wrapped" escaped (at fraction 0 the
  first tap weighs 0; only `tape_beat` had caught it). Mutants "head one sample late" and "head at D's fraction"
  replace the two D mutants: `mutate_tape.py` 71 of 71.
- `make alias-tape`: still 10 of 25 over, the same cases. P1 at 100 % forward: 10 kHz −0.1 dB, 5 kHz −0.6 dB (were
  −13.1, −1.4). One number worse: 10 kHz at 200 % now reads on integers too, so the fold (T4) is −12.3 dBFS (was
  −25.3, the Hermite's low-pass hiding part of it). Recorded in docs/ALIASING.md.
- `tape_beat` regenerated with REASON (206757f0…). `make test`, `sanitize`, `target`, `ui-rules`, `cost` (TAPE
  851.5), `demo-tape`, `app-device` (built, not installed) rc=0.

## For the checkpoint (as presented)

1. **Cost**: the TAPE 851.4 cycles/frame ×2 against `NPIQ_CYC_TAPE` 100; the whole render 9 347.3 (208 % of 4 496).
   Reported, as FM and CLOUD: accept until M0, or ask for a cheaper read (fewer zone tests, a steady path).
2. **T1, the forward read's passband**: (a) start the forward head at 3 (0 cycles; 22 µs drift a re-recorded pass,
   recommended), or keep 2.518.
3. **T2–T5, aliasing**: accept (recommended), or the costed remedies (6-point read +30, polyphase read +80 and 2 KiB,
   longer half-band +20, ADAA1 clamp +25).
4. **RAM**: engine 44 B left; `.app_ram` 124 B left; SRAM free 10 736 B with the 256 KiB line. The three XIP moves.
5. **Deviations 1–12**, the `tape_beat` golden written within the apply, the equivalent mutant removed.
6. **Listen**: `build/demo-tape/tape_stages.wav`, `build/demo-tape/tape_hold.wav`.
