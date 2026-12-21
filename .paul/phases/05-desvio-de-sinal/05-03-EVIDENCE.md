# 05-03 EVIDENCE — the tape echo and the reverb on the sends

Host runs, 2026-12-20, branch phase-1-recon. Nothing installed on the FM-1 (`make app-device` builds only).

## Runs

```
make test rc=0            (gcc and clang; old goldens and 18 scenes unchanged; fx_beat at every block size)
make sanitize rc=0
make target rc=0          (core symbols ok)
make cost rc=0            (ECHO / REVERB reported, not gates; KIT + SEQ within its line)
make ui-rules rc=0
make app-test rc=0
make demo-app rc=0
make demo-fx rc=0
make alias-fx rc=0        (round trip 6 of 6 pass; echo and reverb reported, to the checkpoint)
make app-device rc=0      (build only)
mutate_fx rc=0 35 of 35 caught
mutate_cloud 20/20, mutate_engine_cloud 17/17, mutate_engine_fm 18/18, mutate_engine_pitch 20/20,
  mutate_engine_sound 18/18, mutate_fm 26/26, mutate_mix 25/25, mutate_mts 20/20, mutate_wear 27/27
unshare -rn make emu-smoke rc=0  (screen identical to ref_demo; audio correlation 1.0000 at lag 1709; a hint)
```

## Goldens (make test)

Unchanged, gcc and clang: core d065e8d6, kit 8f882216, fm_beat 0e87274d, cloud_beat 4ce52326, cloud_demo 03313963,
pitch_beat 66e60cb9, sound_beat f9cbb208, mix_beat 2010241f, wear_beat 605a4d60, fm aeb52a04, cloud 981c5389; UI
18 scenes.

New: **fx_beat c14492f1** (`npiq_render --instrument --fx-demo --fm-patch 4 --cloud-patch 1 --seconds 10`), written
once by `make golden-fx-beat` (gcc = clang), checked at blocks 1 7 64 128 256 1000 and random.

## Tests

- `test_echo` 108 checks: block and clamp; off and attach (NULL, short); landing time 20–1 000 ms within 0.08 Fs
  samples (converters' round trip 5.036 Fs taken off); sync at 120 BPM and its clamps; repeats fall by f ±1 dB at
  30/50/80/95 %; 120 % for 60 s with a DC offset in the burst: peak 0.9086, last second 0.886, DC −3.9e-4; tone and
  damp tables (8 kHz → 1.5 / 2 kHz ±10 %) and tone 60 measured at 3 kHz; wow +0.2000 / −0.1996 %; glide ≤ 1/32 of the
  gap a tick, ≤ 8, steps ≤ 1.5 × the sine's own + 1e-3; the loop runs on unheard at return 0 and comes back; skip with
  a clean line; block independence (1, 7, 64, 128, 1000, random, edits at call boundaries); NaN / 1e30 / −Inf bursts;
  panic fade, clear ≤ 64 B a tick, muted until clean, a fresh echo after; engine: zeroed block = old output, block in
  force at init, stop keeps the tail, edit taken once, panic clears, WEAR shapes the FX tail.
- `test_reverb` 19 checks: T60 (interrupted noise) 0.309 / 1.008 / 2.971 / 7.918 s for 0.3 / 1.011 / 2.987 / 8 s;
  damp 60: 2.64 s at 500 Hz, 0.90 s at 8 kHz (damp 0: 2.98 / 2.97); density ≥ 283 samples a 10 ms window; L/R
  ρ = 0.066; 60 s full-scale noise at decay 100: peak 2.434, energy never grows after, lines all zero 20 s later;
  block independence; skip with clean lines.

## Sizes (make target, make app-device)

```
sizeof(npiq_fx) on target (plan 05-03): 284 (+ 8 B block, <= 360); npiq_engine leaves 208 B of 24 576 for 05-04;
  fx/echo/reverb.o fx.text=3340 fx.rodata=832 echo.text=402 reverb.text=1506
sizeof(npiq_engine) on target: 24368
sizeof(npiq_pattern) on target: 2784
ok    app RAM code (.app_ram): 43124 B, 141 functions
ok    image 224956 B; SRAM 194680 B of 475136: RAM code 46532 B, .data+.bss 116564 B, pool 31572 B; free 280456 B
```

- `.app_ram` 43 124 B against `NPIQ_RAM_RAMCODE` 40 960: **over by 2 164** (checkpoint).
- `.data+.bss` 57 604 → 116 564 B (+58 960: echo line 45 056 + reverb line 13 568 + the engine's growth).
- The app's buffers are checked against `NPIQ_RAM_ECHO` / `NPIQ_RAM_REVERB` by static asserts in app.c.

## Cost (make cost, FX part)

```
  TAKE   fx_take (compare, copy, npiq_fx_set)                  71      0.6
  RUN    npiq_fx_run's own code                               320      2.5
  TICK   fx_tick x 9 (control, sin, glide, ramps, flushes)     6633     51.8
  DECAY  npiq_reverb_decay (4 exp2, once)                     212      1.7
  CLEAR  fx_clear (32 samples, once)                          622      4.9
  FRAMES fx_frames' own code                                  882      6.9
  DOWN   fx_down: two decimators                            35338    276.1
  UP     fx_up: two interpolators                           26827    209.6
  ECHO   npiq_echo_run (the loop)                           13086    102.2
  REVERB npiq_reverb_run (diffusers, FDN)                   38772    302.9
ECHO:              378.4 cycles/frame x2 = 315 % of NPIQ_CYC_ECHO (120): over (shown at the 05-03 checkpoint)
REVERB:            580.7 cycles/frame x2 = 415 % of NPIQ_CYC_REVERB (140): over (shown at the 05-03 checkpoint)
whole instrument render x2: KIT + SEQ 3062.7 + FM 970.1 + CLOUD 999.1 + MIX + LIMITER 360.0 + WEAR 1135.0
  + FX 959.1 = 7485.9 cycles/frame against 4496 (167 %): over (reported, not a gate: M0 decides)
```

## Aliasing (make alias-fx)

See docs/FX.md "Aliasing" (grid committed in ab78658 before measuring). Round trip: 6 of 6 pass (A10 ≤ −73.8 dB).
Echo: real aliasing from the loop's soft clip at Fs/2 (e.g. 5 kHz → its 3rd harmonic folds to ~7 kHz), plus the
wow's pitch smear over the repeats that the grid's ±6-bin band counts as alias (diagnostic column ±5 %, added after
the first run). Reverb: linear; SAR 56–61 dB from the build-up transient.

## Demo levels (build/demo-fx/fx_demo.wav, peak / RMS per 2 s)

```
0:0.25/0.051 2:0.27/0.047 4:0.23/0.046 6:0.31/0.048 8:0.26/0.046 10:0.31/0.048 12:0.28/0.050 14:0.27/0.052
16:0.28/0.052 18:0.33/0.061 20:0.33/0.076 22:0.40/0.083 24:0.35/0.122 26:0.43/0.155 28:0.51/0.198 30:0.27/0.047
32:0.13/0.010 34:0.00/0.000 36:0.00/0.000 38:0.00/0.000
```

## RT review (core/fx/*, fx_take and the wiring in core/engine.c)

Checklist of /rt-safety-reviewer (sections A–D), audio entry `npiq_render` → `bus_chunk` → `npiq_fx_run`:

- A (forbidden): no allocation, lock, I/O, printf, libc or libm (`check_core_symbols` on 23 target objects; memcpy /
  memset avoided by volatile word copies). No division per sample (`npiq_fx_echo_target`'s one division at a change
  of block or tempo). No writable global: the lines are attached by the caller.
- B (contracts): any n including 0; in-place on the bus, the sends read only; block independence on a 32-frame tick of
  the FX's own frame count, the half-rate parity from the same count; a call of 256 frames clears at most 512 B.
- C (communication): the block reaches the audio thread through the pattern handover (`fx_take` compares and copies
  word by word at a call's start, as `wear_take`). `npiq_engine_fx_attach` is init-only (app_init, before the audio
  starts), documented in npiq.h.
- D (numeric): sends sanitised at the entry (NaN → 0, ±4 clamp); float states flushed below 1e-15 once a tick; int16
  lines carry no denormals; truncation toward zero (echo) and below 16 steps (reverb) ends tails in exact zeros, so the
  quiet counters are exact.
- RT-01 [S3] `fx_frames` holds 4 × 16 floats (256 B) on the stack: bounded, fine on the audio stack; noted.
- RT-02 [S3] `.app_ram` over its line by 2 164 B: a RAM budget, not a glitch (checkpoint).
- RT-03 [S3] `fx_tick` runs the reverb's 4 exp2 on a tick after a block change only; bounded, counted in the cost.

Verdict: **approved with S3**.
