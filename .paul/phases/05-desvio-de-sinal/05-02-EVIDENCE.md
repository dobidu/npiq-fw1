# 05-02 EVIDENCE — WEAR on the master bus

Host runs, 2026-12-20, branch phase-1-recon. Nothing installed on the FM-1 (`make app-device` builds only).

## Runs

```
make test rc=0
make sanitize rc=0
make target rc=0
make cost rc=0
make ui-rules rc=0
make app-test rc=0
make demo-app rc=0
make demo-wear rc=0
make alias-wear rc=0 (reports; saturation 12 of 16 fail, to the checkpoint)
make app-device rc=0 (build only)
unshare -rn make emu-smoke rc=0
mutate_wear rc=0 27 of 27 caught
mutate_mix rc=0 25 of 25 caught
mutate_engine_fm rc=0 18 of 18 caught
mutate_engine_cloud rc=0 17 of 17 caught
mutate_engine_pitch rc=0 20 of 20 caught
mutate_engine_sound rc=0 18 of 18 caught
mutate_mts rc=0 20 of 20 caught
mutate_fm rc=0 26 of 26 caught
mutate_cloud rc=0 20 of 20 caught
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
wear_beat golden ok (gcc): 605a4d60e4d39866a1bb6c62378ec1f0d0f7f8a58efa96599519232ce06116a2
ui golden ok (gcc): 18 scenes
golden ok (gcc): d065e8d61708307dcf84e793b7d7e8a0a68a0d2ea2261a789f106142566ef42e
cloud golden ok (clang): 03313963aa9c012230068af4ebd451a65a06775f5e9273e27a975b441c393a17
kit golden ok (clang): 8f882216de56d12b2a8a7ee4e8fbabd97c6b9992149204909a6e1c90684e1066
fm golden ok (clang): 0e87274d66e07f1ff8ac58f8e6e28b68e1748df8eaf6b09d42055920720ab8f5
cloud_beat golden ok (clang): 4ce52326a799f0f7625a73270ef5f7e9521bc689d19be4a20a8bdb89154105c8
pitch_beat golden ok (clang): 66e60cb9b2539e019e5824d85ee44a916d239a476c9a1d6b628890c6819aeed8
sound_beat golden ok (clang): f9cbb2086fe5ccea26d9ddaeac40f597bbfbe839524ea992dcfbf87a8e285923
mix_beat golden ok (clang): 2010241f90472a26f2b2a6ab566c970baa1db6905c8693d8f8f5412f943b9e5f
wear_beat golden ok (clang): 605a4d60e4d39866a1bb6c62378ec1f0d0f7f8a58efa96599519232ce06116a2
ui golden ok (clang): 18 scenes
golden ok (clang): d065e8d61708307dcf84e793b7d7e8a0a68a0d2ea2261a789f106142566ef42e
budget doc ok: 35 rows match core/budget.h
```

## Sizes (make target, make app-device)

```
sizeof(npiq_engine) on target: 24056
sizeof(npiq_pattern) on target: 2776
sizeof(npiq_wear) on target (plan 05-02): 724 of 900; npiq_engine leaves 520 B of 24 576 for 05-03 / 05-04; wear.o .text=4344 .rodata=108 
loader: image 16048 B at 0x1c0a800, bss end 0x1c15fb0
  ok    app RAM code (.app_ram): 37680 B, 126 functions, 126 with the RAM code they call (.ram_text 41088 B in all); calls out of RAM or through a pointer allowed in cloud_begin, cloud_chunk (ram_code_allow)
  ok    image 218308 B; SRAM 130264 B of 475136: RAM code 41088 B, .data+.bss 57604 B, pool 31572 B; free 344872 B (8192 kept spare)
```

## Cost (make cost, WEAR part)

```
WEAR, one block of 256 (worst: every stage at 100 %, ramps running, a crackle every tick, a block taken, 9 runs each with a tick and the ring zeroed; docs/WEAR.md "Cost"), cycles a block and cycles/frame x2:
  TAKE  wear_take (compare, copy, npiq_wear_set)             1119      8.7
  RUN   npiq_wear_run's own code                              687      5.4
  TICK  wear_tick x 9 (control, exp2, log2) + ring zeroed once    14696    114.8
  ENTRY wear_entry (NaN / Inf / huge)                        8354     65.3
  SAT   saturation (ADAA1)                                  61046    476.9
  RATE  rate (S&H)                                           5579     43.6
  BITS  bits                                                10546     82.4
  WOW   wow/flutter (ring, interpolated read)               22821    178.3
  NOISE noise/crackle                                       11575     90.4
  COMP  compressor                                           8862     69.2
WEAR:             1135.0 cycles/frame x2 = 493 % of NPIQ_CYC_WEAR (230): over (shown at the 05-02 checkpoint)
instrument path x2: KIT + SEQ 3061.5 + MIX + LIMITER 359.9 = 3421.4 cycles/frame against NPIQ_CYC_SEQ + NPIQ_CYC_KIT + NPIQ_CYC_MIX + NPIQ_CYC_LIMITER = 3063: over (shown at the 05-01 checkpoint)
whole instrument render x2: KIT + SEQ 3061.5 + FM 970.1 + CLOUD 999.1 + MIX + LIMITER 359.9 + WEAR 1135.0 = 6525.6 cycles/frame against NPIQ_CYC_CEILING - NPIQ_CYC_PLATFORM = 4496 (145 %): over (reported, not a gate: M0 decides)
```

## Aliasing (make alias-wear)

```
WEAR aliasing (plan 05-02; gated cases: SAR >= 60.0 dB, AMAX <= -70.0 dB, 20 Hz..16 kHz; Fs 44117.647 Hz; 8192-point Blackman-Harris; A2k in dBFS)

saturation alone (gated: ADAA1, the stage as built; the plain curve beside it for the comparison)
pct  f0 Hz  in dBFS  |  ADAA1: SAR dB  AMAX dB    fa Hz  A2k dBFS verdict |  plain: SAR dB  AMAX dB    fa Hz  A2k dBFS verdict
 50   1000      -12  |            90.2    -94.1     1039    -106.5 pass    |            90.2    -94.1     1039    -106.4 pass   
 50   1000        0  |            85.6    -88.7    15117     -97.2 pass    |            77.2    -80.9    15117     -94.2 pass   
 50   5000      -12  |            88.9    -92.7     4960    -152.8 pass    |            88.9    -92.7     4960    -153.8 pass   
 50   5000        0  |            62.1    -63.3     9118     -85.7 FAIL    |            43.2    -43.1     9118     -61.6 FAIL   
 50  10000      -12  |            57.7    -58.2    14115    -163.2 FAIL    |            40.2    -40.7    14115    -163.5 FAIL   
 50  10000        0  |            32.7    -33.9    14115    -111.4 FAIL    |            21.2    -22.2    14115     -61.8 FAIL   
 50  15000      -12  |            48.3    -48.1      883     -64.0 FAIL    |            40.2    -40.0      883     -52.2 FAIL   
 50  15000        0  |            28.8    -28.7      883     -33.4 FAIL    |            21.2    -21.5      883     -24.5 FAIL   
100   1000      -12  |            85.3    -88.0    15117    -106.7 pass    |            77.2    -80.9    15117    -105.0 pass   
100   1000        0  |            55.7    -58.2    15117    -106.1 FAIL    |            46.4    -50.8    15117     -75.6 FAIL   
100   5000      -12  |            56.4    -56.7     9118     -79.3 FAIL    |            42.9    -42.8     9118     -67.3 FAIL   
100   5000        0  |            31.0    -31.1     9118     -58.8 FAIL    |            16.4    -17.8     9118     -33.5 FAIL   
100  10000      -12  |            29.1    -29.8    14115     -85.0 FAIL    |            14.2    -14.8    14115     -67.5 FAIL   
100  10000        0  |            18.5    -19.8    14115     -56.4 FAIL    |             8.3    -10.4    14115     -33.7 FAIL   
100  15000      -12  |            20.7    -20.6      883     -37.0 FAIL    |            14.2    -14.1      883     -26.5 FAIL   
100  15000        0  |            16.7    -16.8      883     -31.4 FAIL    |             8.3     -9.6      883     -21.6 FAIL   

saturation: 12 of 16 ADAA1 cases fail; the plain curve fails 12 of 16

rate and bits alone (reported, not gated: the images are the effect, HANDOFF 5.4)
stage pct  f0 Hz   SAR dB  AMAX dB    fa Hz  A2k dBFS
rate   50   1000     15.2    -18.7     8396     -46.9
rate   50   5000     -2.4      1.3     4395     -27.5
rate  100   1000      2.9     -7.2      883     -42.1
rate  100   5000    -15.9     14.2     1002     -21.2
bits   50   1000     74.9    -85.0    10529    -100.3
bits   50   5000     76.5    -83.3    13824    -101.2
bits  100   1000     22.5    -31.7    11116     -45.7
bits  100   5000     16.2    -18.7    10884     -38.9

compressor alone at 100 % (+12 dB over its -24 dBFS threshold): power 2..16 kHz relative to the whole
signal         compressed   dry
55 Hz burst       -102.1    -110.8
1 kHz sine         -90.5    -115.2

the whole macro (every stage following it), 1 kHz at -12 dBFS: reported
macro   SAR dB  AMAX dB    fa Hz  A2k dBFS
   33     20.7    -22.6    11961     -66.2
   66      9.5    -13.2      883     -37.1
  100     -3.8     -0.5      883     -21.2
```

## emu-smoke (a hint)

```
screen at 1900 ms vs ref_demo.png: identical (0 of 57600 pixels differ)
screen at 11500 ms (playing): 7 colours, 210 pixels changed since 1900 ms
audio: 44118 Hz stereo s16le (fm1-live --record), 13.00 s recorded; after PLAY (2000 ms, 10.00 s): RMS -33.3 dBFS, peak 0.1404
audio vs host_instrument.wav (44118 Hz, RMS -31.0 dBFS): correlation 1.0000 at lag 1965 samples (44.5 ms)
emu-smoke: pass (a hint, not an acceptance criterion)
```

## Demo levels (build/demo-wear/wear_demo.wav, RMS dBFS / peak per 2 s)

```
0-20 s macro 0 -> 100 %: -26.5/0.24 ... -23.8/0.24 (12 s), -19.9/0.49 (14 s), -17.3/0.70 (16 s), -18.0/0.75 (18 s)
20-38 s each stage alone at 100 %: -24.2/0.33, -25.4/0.23, -27.1/0.26, -27.3/0.38, -27.2/0.26, -26.6/0.25,
        -26.5/0.27, -22.1/0.89 (34 s, compressor), -20.1/0.89
38-40 s off: -27.1/0.28
```

## RT review (core/wear/wear.c, wear_take in core/engine.c)

Call graph from `npiq_render` → `wear_take` → `npiq_wear_set`; `bus_chunk` → `npiq_wear_run` → `wear_tick`
(`wexp2`, `wsin`, `npiq_log2`), `wear_entry`, `wear_sat`, `wear_rate`, `wear_bits`, `wear_wow`, `wear_noise`,
`wear_comp`. All source in core/; no libc or libm (`check_core_symbols` ok), no SDK.

- A (forbidden): no allocation, lock, wait, I/O, printf, flash. None found.
- B (contract): `m == 0` returns at once; in place on the bus; any block size, bit for bit (tested 1 … 4096 and random).
- C (communication): the master block reaches the audio thread only through the published pattern, copied a word
  at a time at a call's start (`wear_take`), the same as the SIGNAL blocks.
- D (numeric): every loop bounded (6 stages, 128 ring words, the run's frames); one division, on the ADAA knee crossing
  only and with |du| >= 1e-3; detector snaps below 1e-6, ramps within 1e-4; the hiss filter is fed by noise and reset
  at turn-on; NaN / Inf cleared at the entry.

```
RT-01 [S3] core/wear/wear.c:175 - the wow ring (128 words) is zeroed inside the audio call when the stage turns on
  Rule: 20 D (no large reinitialisation in the callback)
  Note: bounded, at most once a call, counted in the cost (ZERO); kept: the ring must be clear before the wet rises.
RT-02 [S3] core/wear/wear.c:305 - a division on the knee crossing in the per-sample loop
  Rule: 20 D (cost of a variable path)
  Note: guarded (|du| >= 1e-3); the cost model counts it on every sample.
```

S1: 0, S2: 0, S3: 2. Black boxes: none. Verdict: approved with S3.
