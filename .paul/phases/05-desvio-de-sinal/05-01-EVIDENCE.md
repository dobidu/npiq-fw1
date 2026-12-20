# 05-01 EVIDENCE — mix bus and master limiter

Host runs, 2026-12-20, branch phase-1-recon. Nothing installed on the FM-1 (`make app-device` builds only).

## Runs

```
make test rc=0
make sanitize rc=0
make target rc=0
make ui-rules rc=0
make app-test rc=0
make demo-app rc=0
make demo-mix rc=0
make alias-limiter rc=0
emu-smoke rc=0
mutate_mix rc=0 25 of 25 caught
mutate_engine_sound rc=0 18 of 18 caught
mutate_engine_pitch rc=0 20 of 20 caught
mutate_engine_fm rc=0 18 of 18 caught
mutate_engine_cloud rc=0 17 of 17 caught
mutate_mts rc=0 20 of 20 caught
```

## Goldens (make test)

```
cloud golden ok (gcc): 03313963aa9c012230068af4ebd451a65a06775f5e9273e27a975b441c393a17
kit golden ok (gcc): 8f882216de56d12b2a8a7ee4e8fbabd97c6b9992149204909a6e1c90684e1066
fm golden ok (gcc): 0e87274d66e07f1ff8ac58f8e6e28b68e1748df8eaf6b09d42055920720ab8f5
cloud_beat golden ok (gcc): 4ce52326a799f0f7625a73270ef5f7e9521bc689d19be4a20a8bdb89154105c8
pitch_beat golden ok (gcc): 66e60cb9b2539e019e5824d85ee44a916d239a476c9a1d6b628890c6819aeed8
sound_beat golden ok (gcc): f9cbb2086fe5ccea26d9ddaeac40f597bbfbe839524ea992dcfbf87a8e285923
mix_beat golden ok (gcc): 2010241f90472a26f2b2a6ab566c970baa1db6905c8693d8f8f5412f943b9e5f
ui golden ok (gcc): 18 scenes
golden ok (gcc): d065e8d61708307dcf84e793b7d7e8a0a68a0d2ea2261a789f106142566ef42e
cloud golden ok (clang): 03313963aa9c012230068af4ebd451a65a06775f5e9273e27a975b441c393a17
kit golden ok (clang): 8f882216de56d12b2a8a7ee4e8fbabd97c6b9992149204909a6e1c90684e1066
fm golden ok (clang): 0e87274d66e07f1ff8ac58f8e6e28b68e1748df8eaf6b09d42055920720ab8f5
cloud_beat golden ok (clang): 4ce52326a799f0f7625a73270ef5f7e9521bc689d19be4a20a8bdb89154105c8
pitch_beat golden ok (clang): 66e60cb9b2539e019e5824d85ee44a916d239a476c9a1d6b628890c6819aeed8
sound_beat golden ok (clang): f9cbb2086fe5ccea26d9ddaeac40f597bbfbe839524ea992dcfbf87a8e285923
mix_beat golden ok (clang): 2010241f90472a26f2b2a6ab566c970baa1db6905c8693d8f8f5412f943b9e5f
ui golden ok (clang): 18 scenes
golden ok (clang): d065e8d61708307dcf84e793b7d7e8a0a68a0d2ea2261a789f106142566ef42e
budget doc ok: 35 rows match core/budget.h
```

## Cost (make cost, mix part)

```
the mix bus, one block of 256 (worst: every block changed, the send buses cleared, a 64-sample ramp and every send on; docs/MIX.md):
  SET   npiq_mix_set (a block's gains, a ramp started)        105
  SENDS npiq_mix_sends                                        18
  TAKE  signal_take (compare, copy, SET x 3, SENDS x 3, clear)     1780
  ST    npiq_mix_stereo, the KIT (ramp + sends)              6743
  MO    npiq_mix_mono, a pool (ramp + sends) x 2            8862
  BUS   bus_chunk's own code (the calls)                          50
MIX:               205.4 cycles/frame x2 = 342 % of NPIQ_CYC_MIX (60): over (shown at the 05-01 checkpoint)
  LIM   npiq_limit, every frame over the threshold         19765
LIMITER:           154.4 cycles/frame x2 = 257 % of NPIQ_CYC_LIMITER (60): over (shown at the 05-01 checkpoint)
instrument path x2: KIT + SEQ 3062.0 + MIX + LIMITER 359.9 = 3421.9 cycles/frame against NPIQ_CYC_SEQ + NPIQ_CYC_KIT + NPIQ_CYC_MIX + NPIQ_CYC_LIMITER = 3063: over (shown at the 05-01 checkpoint)

whole instrument render x2: KIT + SEQ 3062.0 + FM 970.1 + CLOUD 999.1 + MIX + LIMITER 359.9 = 5391.0 cycles/frame against NPIQ_CYC_CEILING - NPIQ_CYC_PLATFORM = 4496 (120 %): over (reported, not a gate: M0 decides)
estimate: R + sum (K - A) = 391937 cycles/block = 1531.0 cycles/frame; NPIQ_CYC_SEQ + NPIQ_CYC_KIT + NPIQ_CYC_MIX + NPIQ_CYC_LIMITER = 3063
with the x2 uncertainty factor: 3062.0 cycles/frame = 100 %
```

## Target sizes

```
sh tests/check_core_symbols.sh /home/bidu/.jieli/toolchain/pi32v2/bin/nm build/target/core/engine.o build/target/core/voice/probe.o build/target/core/mix/out.o build/target/core/mix/mix.o build/target/core/mix/limiter.o build/target/core/util/fixed.o build/target/core/clock/clock.o build/target/core/seq/seq.o build/target/core/seq/demo.o build/target/core/voice/kit.o build/target/core/voice/fm.o build/target/core/voice/fm_sine.o build/target/core/voice/fm_patches.o build/target/core/pitch/tuning.o build/target/core/pitch/pmod.o build/target/core/pitch/mts.o build/target/core/voice/cloud.o build/target/core/voice/cloud_saw.o build/target/core/voice/cloud_patches.o
sizeof(npiq_engine) on target: 23304
mix.o / limiter.o text and rodata (plan 05-01): mix .text=1118 mix .rodata=1588 limiter .text=204 
loader: image 16048 B at 0x1c0a800, bss end 0x1c15fb0
  ok    app RAM code (.app_ram): 33316 B, 113 functions, 113 with the RAM code they call (.ram_text 36724 B in all); calls out of RAM or through a pointer allowed in cloud_begin, cloud_chunk (ram_code_allow)
  ok    image 213724 B; SRAM 125144 B of 475136: RAM code 36724 B, .data+.bss 56836 B, pool 31572 B; free 349992 B (8192 kept spare)
```

## Limiter aliasing (make alias-limiter)

```
limiter aliasing (plan 05-01; threshold SAR >= 60.0 dB, AMAX <= -70.0 dB, 20 Hz..16 kHz; Fs 44117.647 Hz; 8192-point Blackman-Harris)
f0 Hz   over dB  frame    SAR dB  AMAX dB    fa Hz   A2k dB  verdict   | hard clip at thr: SAR dB  AMAX dB
  1000        6  onset       62.6    -66.6     1120    -66.6  FAIL      |                 50.1    -55.8
  1000        6  steady      62.6    -66.6     1120    -66.6  FAIL      |                 50.1    -55.8
  1000       12  onset       61.9    -66.2     1120    -66.2  FAIL      |                 42.3    -47.5
  1000       12  steady      61.9    -66.2     1120    -66.2  FAIL      |                 42.3    -47.5
  5000        6  onset       55.2    -59.9     6764    -69.8  FAIL      |                 30.5    -32.5
  5000        6  steady      55.2    -59.9     6764    -69.8  FAIL      |                 30.5    -32.5
  5000       12  onset       48.2    -52.6     6764    -60.4  FAIL      |                 21.1    -21.3
  5000       12  steady      48.2    -52.6     6764    -60.4  FAIL      |                 21.1    -21.3
 10000        6  onset       51.3    -54.9    10588    -72.2  FAIL      |                 12.7    -13.5
 10000        6  steady      51.3    -54.9    10588    -72.2  FAIL      |                 12.7    -13.5
 10000       12  onset       48.4    -53.8    10588    -63.6  FAIL      |                  9.3    -10.9
 10000       12  steady      48.4    -53.8    10588    -63.6  FAIL      |                  9.3    -10.9
 15000        6  onset       56.4    -58.8    13237    -70.7  FAIL      |                 12.7    -12.7
 15000        6  steady      56.4    -58.8    13237    -70.7  FAIL      |                 12.7    -12.7
 15000       12  onset       46.9    -49.3    13237    -61.2  FAIL      |                  9.1    -10.0
 15000       12  steady      46.9    -49.3    13237    -61.2  FAIL      |                  9.1    -10.0

kick-like burst (55 Hz, tau 150 ms, +12 dB over the threshold): reported, not gated
  limited  : power 2..16 kHz relative to the whole burst   -66.8 dB
  unlimited: power 2..16 kHz relative to the whole burst  -120.2 dB

16 failing case(s) of 16
```

## Demo (make demo-mix), peaks by 10 s section

```
0-10 s  limited -12.29 dBFS, unlimited -12.29, 0 clipped samples, identical
10-20 s limited -10.47 dBFS, unlimited -10.47, 0 clipped samples, identical
20-30 s limited  -1.00 dBFS, unlimited  0.00, 5 clipped samples, max difference 0.170
```

## emu-smoke (unshare -rn; a hint)

```
command: unshare -rn timeout 600 fm1-live --fwsc PACKAGE --shot 13000 --record frames --lcd-only --flash flash.bin
env: FM1_BENCH_KEYS=2000:PLAY,2150:PLAY^,12150:PLAY,12300:PLAY^ FM1_STRICT=<unset>
timeout: 600 s
exit: 0
wall: 2.975916685 s for 13000 ms of firmware time
python3 -I tools/emu/check_emu_run.py build/emu/npiq build/app/ref_demo.png build/emu/host_instrument.wav --pre-ms 1900 --play-ms 2000
boot: first non-blank frame at 160 ms
screen at 1900 ms vs ref_demo.png: identical (0 of 57600 pixels differ)
screen at 11500 ms (playing): 7 colours, 210 pixels changed since 1900 ms
audio: 44118 Hz stereo s16le (fm1-live --record), 13.00 s recorded; after PLAY (2000 ms, 10.00 s): RMS -33.3 dBFS, peak 0.1404
audio vs host_instrument.wav (44118 Hz, RMS -31.0 dBFS): correlation 1.0000 at lag 1965 samples (44.5 ms)
emu-smoke: pass (a hint, not an acceptance criterion)
```

## RT review (rt-safety-reviewer, after Task 2)

Entry point: `npiq_render` (core/engine.c), called from fm1-base's `app_render` in the audio interrupt. Bare-metal
C99 on pi32v2, single core. New code on the audio path: `signal_take`, `sends_update`, `sends_clear`,
`npiq_mix_set`, `npiq_mix_gains`, `npiq_mix_sends`, `npiq_mix_stereo`, `npiq_mix_mono` (core/mix/mix.c),
`npiq_limit` (core/mix/limiter.c). Not on the audio path: `signal_init`, `npiq_limit_init` (init only, before the
render can run), `npiq_pattern_signal_set` (UI thread, on the edit copy).

**Call graph, section A (prohibitions).**
- No allocation, lock, wait, I/O, printf or flash access in any function above.
- No libc or libm call: `check_core_symbols` passes on the target objects (19), so there is no memcpy or memset.
  The copies and zeroings are volatile word loops.
- No calls through a pointer.
- `npiq_mix_*` and `npiq_limit` are `NPIQ_HOT` (RAM code). `signal_take`, `sends_clear` and `bus_chunk` are
  `NPIQ_HOT NPIQ_NOINLINE`.
- `make app-device`'s RAM-code check passes: 113 functions, all of whose callees are RAM code.

**Section B (contracts).**
- `n = 0`: no chunk runs, and `signal_take` only compares and copies; `npiq_limit` with m = 0 does nothing.
- Block size: the ramp is carried in `left`, and the limiter's state is one float. Both are independent of the
  split, which `test_ramp`, `test_lim_blocks` and mix_beat at 1/7/64/128/256/1000/random check.
- In place: the limiter works in place on the dry bus, with no aliasing of in/out pointers beyond that.

**Section C (communication).**
- The UI writes SIGNAL blocks only into the edit copy of the pattern (`npiq_edit_begin`).
- The render reads the live copy, which the handover (RT-01, docs/CORE.md) keeps immutable while live.
- `signal_take` runs after the handover, at a call's start. There is no shared word outside that protocol.
- `signal_applies` is a volatile counter written only by the render.

**Section D (numerics).**
- Limiter release: d decays to 1e-6 and is then set to 0, so d never reaches a denormal. This settles the
  audit's deferred "denormals in the release" item.
- Ramp: g = tgt − step × left, with table values and finite steps; no decay toward zero.
- NaN and Inf on the bus: Inf is clamped to ±1e30 before the gain (gain stays finite, ≥ thr/1e30); NaN passes and
  the output stage maps it to 0. The limiter's state stays finite (`test_lim_nan_inf`).
- No large memset in the callback: `sends_clear` zeroes 2 × 256 floats once, when the last send goes off (an edit,
  not every call).

**Findings.**

RT-01 [S3] core/mix/mix.c `npiq_mix_gains` — reads `npiq_mix_level_tab` / `npiq_mix_pan_tab` (`.rodata`, XIP
flash) from RAM code in the audio interrupt.
  Rule: 20 §A (no blocking work in the callback); the platform keeps the audio path out of the XIP cache's way
  (plat.h `PLAT_RAM_CODE`).
  Assessment: safe, not a stall risk on correctness. fm1_flash_slice.h turns the XIP back on before interrupts run
  between erase windows. The read happens once per changed block at a call's start, never per sample. The cost is
  one possible cache miss per edit, the same kind the CLOUD's saw tables already take; M0's calibration measures
  it.
  Fix if M0 shows it matters: copy the two tables (1 588 B) into a RAM array at init.

RT-02 [S3] core/engine.c `instrument_chunk` — worst-case mix + limiter cost exceeds its lines in the static model:
MIX 205.4 cycles a frame against 60, LIMITER 154.4 against 60, and the instrument path 3 421.9 against 3 063.
  Rule: 20 §D (worst case bounded and known).
  Assessment: the worst case is bounded (no data-dependent loop; one division a frame at most). It is over the
  budget line, not unbounded. Decision at the 05-01 checkpoint.

RT-03 [S3] `.app_ram` 33 316 B against the 32 768 line (`NPIQ_RAM_RAMCODE`), +1 768 B for the mix and limiter.
  Rule: plat.h RAM code budget; the `packed` layout fits (SRAM free 349 960 B), so the build passes.
  Assessment: a budget-line decision, not a safety fault. Decision at the 05-01 checkpoint.

**Black boxes.** None new. The output stage (`npiq_out_block`) and the pools are unchanged and were reviewed in
03-03, 04-03 and 04-06.

**Count:** S1 0, S2 0, S3 3. **Verdict: approved with S3.**

## Task 3 — checkpoint (Carlos, 2026-12-20): "aprovado"

Approved with the recommendations:
- **Cost:** MIX 205.4, LIMITER 154.4 and the instrument path 3 421.9 (cycles/frame ×2) are recorded for M0, like
  `FM_GLUE_MAX`. No cycle line moves; the reserve stays 407.
- **RAM code:** `NPIQ_RAM_RAMCODE` 32 768 → 36 864 (`NPIQ_RAM_FREE` 18 432 → 14 336). `.app_ram` 33 316 B, 3 548 B
  left.
- **Limiter aliasing:** accepted for now; the 5 ms peak hold goes to 05-06.
- **Listening:** mix_demo.wav and mix_demo_clip.wav approved.

After the line moved: `make test` rc=0, `make target` rc=0, `make app-device` rc=0 (".app_ram 33316 B, 113
functions"; built, not installed), `make cost` rc=0.
