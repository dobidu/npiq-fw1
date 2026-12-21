# 05-04 EVIDENCE — PUMP, key-driven ducking per TRACK

Host runs, 2026-12-21, branch phase-1-recon. Nothing installed on the FM-1 (`make app-device` builds only).

## Runs

```
make test rc=0            (gcc and clang; old goldens and 18 scenes unchanged; pump_beat at every block size)
make sanitize rc=0        (test_pump added to sanitize-one)
make target rc=0          (core symbols ok, 24 objects)
make cost rc=0            (PUMP reported, not a gate; KIT + SEQ within its line: 3 062.4 of 3 063)
make ui-rules rc=0
make app-test rc=0
make demo-app rc=0
make demo-pump rc=0
make alias-pump rc=0      (reported, not gated)
make app-device rc=0      (build only)
mutate_pump rc=0 35 of 35 caught
mutate_cloud 20/20, mutate_engine_cloud 17/17, mutate_engine_fm 18/18, mutate_engine_pitch 20/20,
  mutate_engine_sound 18/18, mutate_fm 26/26, mutate_mix 25/25, mutate_mts 20/20, mutate_wear 27/27, mutate_fx 35/35
unshare -rn make emu-smoke rc=0  (screen identical to ref_demo; audio correlation 1.0000 at lag 1709; a hint)
```

mutate_engine_cloud and mutate_mix each had one anchor on the old `fm_chunk` / `pools_chunk` signature (an ERROR of
the script, not a pass); both anchors updated to `(e, mix, m, ne, duck, pm)` and the scripts rerun: every mutant
caught. The first mutate_pump run missed 3 (the KIT's stereo duck, a hit taken with a panic, the word's depth):
`tests/test_pump.c` gained the checks, rerun 35 of 35.

## Goldens (make test)

Unchanged, gcc and clang: core d065e8d6, kit 8f882216, fm_beat 0e87274d, cloud_beat 4ce52326, cloud_demo 03313963,
pitch_beat 66e60cb9, sound_beat f9cbb208, mix_beat 2010241f, wear_beat 605a4d60, fx_beat c14492f1, fm aeb52a04,
cloud 981c5389; UI 18 scenes.

New: **pump_beat a77518bb** (`npiq_render --instrument --pump-demo --fm-patch 4 --cloud-patch 1 --seconds 10`),
written once by `make golden-pump-beat` (gcc = clang), checked at blocks 1 7 64 128 256 1000 and random.

## Tests

`test_pump` 277 checks: block and clamps; tables against their formulas; envelope shape at releases 0/30/55/80 against
an independent per-sample reference model; retrigger from release and from attack; ramps (lands exactly, re-ramp
mid-ramp); 12 random scenarios × blocks 1/7/64/128/256/1000/random bit for bit against the model; 72 events in one
chunk, a duplicate, the FM key, note-offs not keyed, three TRACKS one envelope; depth 0 or amounts 0 = the old engine
bit for bit; sends ducked (echo bus against the model); routing (the key's own TRACK never ducked; the FM key ducks the
KIT to silence on both channels); returns not ducked; manual hit (merged requests, sample 0), a hit taken with a panic
never fires, panic fall over 32 samples, stop and pattern change keep the envelope, skip at depth 0, the UI word
(depth 50 in hold = 128); the engine's demo at every split, applies == 2.

## Sizes (make target, make app-device)

```
sizeof(npiq_pump) on target (plan 05-04): 40 (+ 8 B block + 32 B mask on the render's stack, <= 128);
  npiq_engine 24452, leaves 124 B of 24 576; pump.o .text=2010 .rodata=608
sizeof(npiq_pattern) on target: 2792
ok    app RAM code (.app_ram): 45516 B, 156 functions, 156 with the RAM code they call (.ram_text 48924 B in all)
ok    image 228152 B; SRAM 197160 B of 475136: RAM code 48924 B, .data+.bss 116660 B, pool 31572 B; free 277976 B
```

- Host `sizeof(npiq_engine)` is exactly 24 576 (8-byte pointers): the state was compacted to fit.
- `.app_ram` 45 516 B against `NPIQ_RAM_RAMCODE` 45 056: **over by 460** (was 43 124; first build 46 664, cut by the
  generated tables and by making init-only and UI-only functions not HOT). Checkpoint.

### After the checkpoint (Carlos: demo heard, RAM option b, cost option a)

`pump_take`, `npiq_pump_set`, `npiq_pump_targets`, `npiq_pump_hit` and the table reads lost `NPIQ_HOT` (XIP: once a
call); `npiq_render` calls `pump_take` through `NPIQ_FAR` and joins `ram_code_allow` in `app/npiq/fm1.toml`. The
init's and `npiq_pump_init`'s `NPIQ_FAR(npiq_pump_set)` became direct calls (XIP to XIP).

```
ok    app RAM code (.app_ram): 44872 B, 149 functions, 149 with the RAM code they call (.ram_text 48280 B in all);
      calls out of RAM or through a pointer allowed in cloud_begin, cloud_chunk, npiq_render (ram_code_allow)
ok    image 228020 B; SRAM 196520 B of 475136: RAM code 48280 B, .data+.bss 116660 B, pool 31572 B; free 278616 B
built, NOT installed: installing waits for M0
```

- `.app_ram` 44 872 B against 45 056: **184 B** left.
- Re-run after the move: `make test` (every golden, pump_beat at every block, 18 scenes), `sanitize`, `target`,
  `cost` (unchanged: 453.1; the cost model counts cycles, not where the code sits), `ui-rules`, `app-test`,
  `demo-pump`: rc=0. `tests/mutate_pump.py`: 35 of 35. `unshare -rn make emu-smoke`: pass (correlation 1.0000).
- Cost: recorded for M0 (option a). The per-chunk envelope buffer (option b) is not taken.
- On the device, `pump_take` runs from XIP once a call: its cache misses are not in the cost model (M0 measures).

## Cost (make cost, PUMP part)

```
  TAKE  pump_take (compare, copy, npiq_pump_set, targets, hit)      248      1.9
  BEGIN npiq_pump_begin (mask, events, TRACKS)                   2211     17.3
  LIVE0 pump_live0 (the live lists)                                83      0.6
  WALK  walk x 2 (envelope, ramps, gain; 63 attacks of 22)      55262    431.7
  DUCK  npiq_pump_duck x 2 + npiq_pump_end                         94      0.7
  WORD  npiq_pump_word (the UI's byte)                             46      0.4
  PANIC npiq_pump_panic                                            47      0.4
PUMP:              453.1 cycles/frame x2 = 1510 % of NPIQ_CYC_PUMP (30): over (shown at the 05-04 checkpoint)
whole instrument render x2: KIT + SEQ 3062.4 + FM 970.2 + CLOUD 999.4 + MIX + LIMITER 360.3 + WEAR 1135.0
  + FX 959.1 + PUMP 453.1 = 7939.5 cycles/frame against 4496 (177 %): over (reported, not a gate: M0 decides)
```

Off or idle: one test a chunk.

## Aliasing (make alias-pump)

Linear time-varying gain; what folds is the gain's spectrum above Fs/2 − f0. −12 dBFS sine, 16 hits/s: the largest
folded sideband is −111.4 dBFS at 10 kHz with the 0.5 ms attack and a full duck, −87.5 dBFS at 19 kHz (worst);
−142.8 dBFS at 10 kHz with the demo's 2 ms attack. Table in docs/PUMP.md. No technique proposed.

## Demo levels (build/demo-pump/pump_demo.wav, peak / RMS / mean depth × env per 2 s)

```
0-8 s off: peak 0.28-0.33, RMS 0.055-0.059, word 0
8-16 (50 %, 1/8): 0.27/0.050 0.31/0.050 0.27/0.050 0.29/0.053, word 0.25-0.28
16-24 (90 %, 1/4): 0.25/0.044 0.25/0.043 0.26/0.043 0.29/0.042, word 0.63
24-28 (snare key): 0.29/0.047 0.32/0.047, word 0.41
28-32 (manual hits, kick muted): 0.11/0.019 0.11/0.020, word 0.60
```

## RT review (core/pump/*, pump_take, pump_live0 and the wiring in core/engine.c)

Checklist of /rt-safety-reviewer (sections A–D), audio entry `npiq_render` → `bus_chunk` → `npiq_pump_*`:

- A (forbidden): no allocation, lock, I/O, printf, libc or libm (`check_core_symbols` on 24 target objects; the mask is
  zeroed by eight stores, the init by volatile words). No exp2 on the audio path (tables in rodata). One division a key
  event (the attack's step), never a sample. No writable global.
- B (contracts): any n including 0; in-place on each TRACK's buffer before its mix call; block independence (every
  split bit for bit against a sample-by-sample model; the manual hit at a chunk's sample 0, the edits at a call's
  start).
- C (communication): the block arrives through the pattern handover (`pump_take` compares and copies word by word at a
  call's start). The manual hit is a request word written by the UI and acknowledged by the render (single writer
  each, no read-modify-write shared); the UI word is written by the render only.
- D (numeric): the release floors at 1e-6 to an exact 0 and IDLE (no denormal tail); the ramps land exactly (target
  − step × samples left); gains stay in [0, 1].
- RT-01 [S3] `bus_chunk` holds the 32 B mask on the stack: bounded; noted.
- RT-02 [S3] `.app_ram` over its line by 460 B: a RAM budget, not a glitch (checkpoint).
- RT-03 [S2] the worst-case cost (453.1 cycles/frame × 2) is 15× its line; on the target it adds to a render already
  over the ceiling (M0 decides, checkpoint).

Verdict: **approved with S2/S3** (the S2 is the budget, carried to the checkpoint and M0).

## Deviations from the plan

1. The key mask is on `bus_chunk`'s stack (32 B), not in the engine: the host engine had no room.
2. Attack and release by generated tables (`tools/pump/gen_pump_tables.py`) instead of exp2 at a block change: RAM code.
3. The attack's step is one division a key event (no stored reciprocal): state size.
4. The state is compacted (u8 targets, values derived from target − step × samples left, u16 counters, one float x for
   astep or env); `pump_merged` is derived (ack − hits), not stored: host engine size.
5. Every render-path function is HOT; init (`npiq_pump_targets_now`), docs/tests (`npiq_pump_release_tau`,
   `npiq_pump_env`, `npiq_pump_value`) are not.
6. Cost model: at most two TRACKS are ducked (the key's own never is), not three as the plan's worst case said; the
   walk's key-event block counted on `NPIQ_ENGINE_EV_MAX` samples, the rest of the loop every sample.
7. The tour's FM and CLOUD are raised (0 / −3 dB) so the pump is heard; the tour prints the mean depth × env too.
8. host/render.c keeps no libm (a Newton square root for the tour's RMS): the mutation scripts link it without -lm.
