# WEAR

WEAR is the signal-degradation chain on the master bus (plan 05-02, HANDOFF 5.4). It is the SIGNAL axis's main
DEVIATION, and its unit is 0–100 % of WEAR. Code: `core/wear/wear.{h,c}`. Tests: `tests/test_wear.c`. Mutants:
`tests/mutate_wear.py`. Golden: `tests/golden/wear_beat.sha256`.

## Where it sits

```
KIT voices ─┐
FM pool  ───┼─ mix bus (level, pan, sends) ─ WEAR ─ limiter ─ MASTER ─ output stage
CLOUD pool ─┘
```

WEAR runs in `bus_chunk` (core/engine.c), after the TRACKS are mixed and before the master limiter. MASTER stays
last. The limiter therefore catches anything WEAR adds (make-up gain, crackle). `tests/test_wear.c`
`test_engine_order` checks this, and the mutant "WEAR after the limiter" is caught.

## The chain

The stages run in this fixed order, each on the stereo bus in place:

| # | Stage | At 100 % | Control |
|---|---|---|---|
| 1 | saturation | drive +18 dB into a cubic soft clip, first-order ADAA, make-up | ramps |
| 2 | rate reduction | sample-and-hold at 2 kHz (Fs·(2000/Fs)^a) | steps at a tick |
| 3 | bit reduction | 4 bits (24 − 20·a), mid-tread, no dither | steps at a tick |
| 4 | wow/flutter | wow 0.6 Hz ±1.0 ms, flutter 7 Hz ±0.05 ms | ramps |
| 5 | noise/crackle | hiss −36 dBFS RMS, crackle 20 a second | ramps |
| 6 | compressor | threshold −24 dBFS, ratio 10:1, make-up 12 dB | ramps |

### The macro and the overrides

The master block sits at the end of the pattern (`npiq_master_signal`, 8 B; the pattern grows from 2 768 to
2 776 B). It holds:

- `wear`: the macro, 0..100 %.
- `stage[6]`: per stage, 0..100 %, or `NPIQ_WEAR_FOLLOW` (0xFF) to follow the macro.

`npiq_pattern_init` sets macro 0 with every stage following it. A zeroed block (every stage held at 0) is also WEAR
off. Either way the bus passes through bit for bit, and every older golden is unchanged.

The macro walks the chain in order. Each stage rises linearly from 0 to 1 across its own stretch of the macro (plan
05-02 AC-2). It is 0 below the stretch and 1 above it:

| Stage | Stretch of the macro |
|---|---|
| saturation | 0–40 % |
| rate | 15–55 % |
| bits | 30–70 % |
| wow/flutter | 45–85 % |
| noise/crackle | 55–95 % |
| compressor | 65–100 % |

### Control tick, ramps, skip

**Tick.** Control runs on a tick of 32 frames, aligned to the frame count since init. A new target (from the block
taken at a call's start) takes effect at the next tick. The output is therefore bit for bit the same under any split
of the render into calls (tested at blocks 1, 7, 64, 128, 256, 1000, 4096 and random, with changes at call
boundaries that are not ticks).

**Ramps.** Saturation, wow/flutter, noise and the compressor ramp their amount per tick with a one-pole filter: 63 %
in 8 ticks (5.8 ms). The amount snaps to its target within 1e-4. Within a tick each coefficient moves linearly toward
its value at the tick's end, so there is no zipper. That end value is landed on exactly at the next tick. Rate and
bits take their target at a tick, by design.

**Continuity at 0.** Each stage tends to its input as its amount tends to 0:

- saturation and wow/flutter crossfade dry → wet;
- the compressor's ratio → 1 and its make-up → 0;
- the hiss fades in over the first 5 % of its amount.

**Skip.** A stage is skipped only once both its target and its smoothed amount are 0 (the wow also waits for its wet
to reach 0). WEAR as a whole is skipped when every stage is: one compare a call, and the frame count still advances.

**Turn-on.** A stage turning on starts from cleared state:

- ADAA history is the first input;
- the S&H holds the current input;
- the wow ring is zeroed, and the wet stays dry until the ring holds a full 128 frames of the new run;
- the compressor's detector starts at 0 and its gain at 1;
- the noise filter starts cleared.

**Entry.** NaN becomes 0, and ±Inf or anything beyond 1e30 becomes ±1e30, at WEAR's entry, whenever any stage runs.
No state ever holds a non-finite value.

**Keep.** A panic, a stop, a pattern change or a patch change keeps WEAR's state: it is the master, not a voice. Init
clears it.

### Stage by stage

**Saturation.**

- The curve is S(u) = u − (4/27)·u³ for |u| ≤ 1.5, and ±1 beyond. That is x − x³/3 scaled so the slope is 1 at 0 and
  the curve is flat at the knee.
- Drive is 10^(18a/20). The output is y = (1 − a)·x + a·m·S̄/drive, where S̄ is the ADAA value and m is the make-up.
- The make-up is a 19-entry table (per dB of drive), measured in double on the plain curve so that a −12 dBFS sine
  keeps its level (±1 dB, tested at 10, 50 and 100 %). |y| ≤ 1 at 100 % for any finite input.
- First-order ADAA (Parker, Zavalishin, Le Bivic, DAFx-16) takes the mean of S over [u₁, u]:
  - Both inside the knee: the difference quotient of F in closed form, (u + u₁)(½ − (u² + u₁²)/27). There is no
    division and no cancellation.
  - Both beyond the knee on one side: ±1.
  - A crossing: (F(u) − F(u₁))/(u − u₁), or S at the midpoint when |u − u₁| < 1e-3. This is the only per-sample
    division, and only on a crossing.

**Rate.**

- A phase accumulator steps by (2000/Fs)^a a frame. Each time it wraps, a new frame is held.
- There is no anti-alias filter: the images are the effect.

**Bits.**

- Levels are 2^(bits − 1) per unit, with bits = 24 − 20a (fractional bits allowed). The quantiser rounds half away
  from 0.
- The input is held to ±4 (headroom, so the stage does not clip a hot bus at small amounts).
- At 100 % a full-scale ramp has at most 17 levels.

**Wow/flutter.**

- A fractional delay is read with linear interpolation from a 128-frame int16 stereo ring (512 B).
- The ring scale is ±2.0 full range (6 dB over full scale); quantisation is about −95 dBFS RMS, part of the stage.
- The delay is 48 frames ± a·(44.1 frames · sin wow + 2.2 frames · sin flutter). The read stays within 1.7 .. 94.3
  frames of the write.
- Measured pitch swing at 100 %: ±0.59 % (wow ±0.38 % plus flutter ±0.22 %).
- The wet is min(1, 20a), slewing at most ¼ a tick. While the stage runs, the master is delayed by about 1.1 ms.

**Noise/crackle.**

- WEAR has its own 32-bit LCG, seeded at init only. A transport start does not reseed it.
- The hiss is white noise through a one-pole lowpass (coefficient ½), scaled to unit RMS, at −72 + 36a dBFS,
  independent on L and R.
- Crackle: once a tick, a click with probability 20·32/Fs·a, at a random frame of the tick. Its amplitude is
  0.02..0.2 with either sign. It lasts 3 frames (×1, ×½, ×¼), the same on both sides.

**Compressor.**

- A feed-forward, stereo-linked peak detector, one pole each way: attack 1 ms, release 100 ms. It sees at most
  +6 dBFS and snaps to 0 below 1e-6.
- Threshold is −24a dBFS, ratio 1 + 9a, make-up 12a dB. The gain is computed once a tick in log2 units (npiq_log2,
  npiq_exp2) and interpolated across the tick.
- At 100 % a −6 dBFS sine settles at −10.2 dBFS.

## RAM and code

- `sizeof(npiq_wear)` is 724 B on the target, against 900 B asserted. Of that, 512 B is the ring.
- The engine adds the 8 B `wear_in` copy and a counter. `sizeof(npiq_engine)` is 24 056 of 24 576 B, which leaves
  520 B for 05-03 and 05-04.
- wear.o is 4 344 B of .text, all RAM code (every stage is on the audio path), and 108 B of .rodata (the make-up
  table, the stretches).

<!-- the cost and the aliasing results are filled in by Task 2's runs -->

## Aliasing

### Grid and threshold (fixed and committed before measuring)

The method is tools/alias/alias_common.py's (04-09): an 8192-point Blackman-Harris window, harmonics ±6 bins,
20 Hz .. 16 kHz. The test signal goes through WEAR alone (`host/wear_tone.c`), after one second of settling. Run it
with `make alias-wear`.

1. **Saturation alone**, gated:
   - At 50 and 100 %, sines at 1, 5, 10 and 15 kHz at −12 and 0 dBFS: 16 cases.
   - Threshold: SAR ≥ 60 dB and AMAX ≤ −70 dB (04-04).
   - ADAA1, the stage as built, and the plain curve beside it, using the stage's settled coefficients.
   - The checkpoint chooses the method with these numbers.
2. **Rate and bits alone**, reported, not gated:
   - At 50 and 100 %, 1 and 5 kHz at −12 dBFS.
   - Their images are the effect (HANDOFF 5.4). The report states them so the aliasing is a choice, not an accident.
3. **Compressor alone** at 100 %, reported:
   - A 55 Hz burst (decay 150 ms, every 0.5 s) and a 1 kHz sine, both at −12 dBFS (+12 dB over its threshold).
   - It reports the power from 2 to 16 kHz against the whole signal, compressed and dry.
4. **The whole macro** at 33, 66 and 100 %, 1 kHz at −12 dBFS: reported.
