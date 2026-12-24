# TAPE: the bus recording itself

Plan 06-01 (HANDOFF 5.3, 6). TAPE is TRACK 4. It records the worn master into a RAM line and plays it back as TRACK
4, at another speed, reversed, or overdubbed. The code is in `core/tape/`:

| File | What |
|---|---|
| `tape.h` | the line's size, the settings block (`npiq_tape_cfg`), the state (`npiq_tape`), the API, the Hermite read |
| `tape.c` | attach, the per-call settings (`npiq_tape_begin`), the play pass, the record pass |

## The line

One `int16_t` line of `NPIQ_TAPE_LEN` = 131 072 samples at Fs/2 (22 058.8 Hz): **5.94 s**, 256 KiB, exactly
`NPIQ_RAM_TAPE`. The app owns it (`app/npiq/app.c`, a static array, checked against `NPIQ_RAM_TAPE`) and attaches it
once at init with `npiq_engine_tape_attach`; the engine grows only by a pointer. Attach zeroes the line once, outside
the audio path. A line shorter than `NPIQ_TAPE_LEN` is refused (the TAPE stays off: nothing is called).

Scale: a sample is the tap's value × 16 384, so the line holds ±2 (6 dB of headroom over full scale) before the
int16 clamp.

## Where it sits

The render order of one chunk (`bus_chunk`, docs/CORE.md):

```
pump_begin -> KIT -> FM -> CLOUD -> TAPE play: duck, mix as TRACK 4 -> pump_end
           -> FX returns -> WEAR -> TAPE record -> limiter -> MASTER
```

- **Record tap: after WEAR, before the limiter** (decision (a), 06 planning). The TAPE records what it hears worn,
  its own playback included (so overdubs accumulate), and the limiter never pumps into the tape.
- **Play: TRACK 4 on the mix bus** (docs/MIX.md): a mono channel with its level, pan and sends, ducked by PUMP like
  the others (docs/PUMP.md). Its chunk is computed from the line before this chunk's record.

## The heads

Time on the line is half-rate: one half-rate sample per even frame since attach. Each chunk has two passes:

- **`npiq_tape_play`** (before the mix): the loop clock, the write head's plan for every half-rate sample of the
  chunk (`wplan`), the zone, the read, and the output through the half-band interpolator (`core/fx/halfrate.h`).
- **`npiq_tape_rec`** (after WEAR): the half-band decimator on (L + R) / 2 (held to ±4, a NaN as 0), and the writes
  at the planned positions: `s = h · 16384 · input + old · dub`, clamped to ±32 767 (each clamp counted in
  `clamps`), truncated toward zero.

**The read leads the write by `NPIQ_TAPE_HEAD` = 3 half-rate samples**, an integer, so at 100 % every read lands on a
sample and the read is flat (at a fraction the 4-point Hermite is a low-pass). The round trip through the interpolator
and the decimator is D = 2.518 (`NPIQ_TAPE_D`; test_alignment measures 2.519 on a 300 Hz sine's phase), so a pass
lands D − 3 = 0.48 half-rate samples (22 µs) earlier than it was read: an overdub drifts 22 µs a pass against the
GRID (1 ms after 45 passes; at dub under 100 % the older layers fade first). docs/ALIASING.md T1.

**The read**: four taps, Niemitalo's 4-point, 3rd-order Hermite (x-form; "Polynomial Interpolators for High-Quality
Resampling of Oversampled Audio", 2001, §6.2.2), wrapped inside the loop.

**The head gap (the zone)**: positions written within the last G = 135 half-rate samples (128 + 4 taps + 3) are
never read: a tap on them gives exactly 0, and a window fades the read over 96 positions behind them (and ahead of
the write head when the speed is not 100 %). So no read sees a half-written chunk, and the output does not depend on
how the render's calls are cut (tested at blocks 1, 7, 64, 256 and random sizes, bit for bit).

## The loop

The loop is TRACK 4's: its loop start is the sequencer's step 0 of TRACK 4 (`npiq_seq.tape_loop`, the frame within
the block, sample-accurate). TRACK 4's length and division set the loop's length; its steps play nothing.

- **The first pass**: armed, the TAPE waits for a loop start, records one loop with dub forced 0 (whatever the line
  held), and its length becomes the loop's. A pass shorter than 512 half-rate samples (23 ms) is no loop: a new first
  pass starts. A pass that fills the line stops there: the loop is 5.94 s.
- **A cut first pass** (disarmed, stopped, a panic): what was written is the loop; silent until the next loop start.
- **Overdub**: each loop start restarts both heads; the write head writes `in · input + old · dub` in place.
- **When the bar is longer than the line, or the tempo slows**: the write head stops at the loop's end and the
  playback fades out over 32 samples until the next loop start.
- **The seam**: the loop's end and start hold a step unless they were written one after the other. The TAPE keeps
  its weight (`seam`, 0…1): 1 when they were not; each pass that writes through the loop start scales it by its dub
  (what is left of the old step under the new material; dub 0 leaves none). A 64-position window fades the read
  toward 1 − seam near the seam.

## The settings

TRACK 4 has no pitch, so its 16-byte pitch slot holds the TAPE's settings (`npiq_track_cfg.slot.tape`, a union whose
size is checked: the pattern does not grow). `npiq_pattern_tape_set` clamps them; `npiq_pattern_pitch_set` refuses
TRACK 4. A zeroed pattern gives 100 %, forward, dub 0, input 100 %.

| Field | Range | Meaning |
|---|---|---|
| `speed` | −75 … +100 | the speed − 100: 25 … 200 % |
| `rev` | 0, 1 | reversed |
| `dub` | 0 … 100 | % of the old material kept under a new pass |
| `input_off` | 0 … 100 | 100 − the input %: what of the bus goes in |

Taken at a call's start (`npiq_tape_begin`). A speed change glides over 441 half-rate samples (20 ms); dub and input
ramp over 32. A loop start restarts the read at D (forward) or at the loop's last sample (reversed); a restart
elsewhere than where the head is crossfades the two heads over 32 samples.

## Arm, erase, panic

- **Arm** (`npiq_engine_tape_arm`, REC tapped with focus TAPE): a level the render reads at a call's start.
- **Erase** (`npiq_engine_tape_erase`, SEL + EDIT on SOUND with focus TAPE): a counter; the render fades the TAPE out
  and then empties it in O(1) (len 0; the line is not cleared). The next armed pass is a first pass.
- **Panic**: disarms (cuts a first pass short) and fades out; the tape is kept.

## Silence

Nothing moves the bus while the TAPE is empty and unarmed: the play pass skips the chunk (moving its counters on as
the samples would), the mix channel ramps without adding (`npiq_mix_skip`), and every older golden is bit for bit
with an empty TAPE attached.

## Placement on the FM-1

`tape.c` is XIP (not `NPIQ_HOT`): the render calls it through `NPIQ_FAR`, `npiq_tape_begin` once a call and
`npiq_tape_play` / `npiq_tape_rec` once each a chunk, from `npiq_render` and `bus_chunk` (fm1.toml's
`ram_code_allow`). Its cache cost on the device is an M0 item, as the CLOUD's. To make room in RAM code, the seldom
paths `npiq_seq_stop`, `npiq_kit_silence` and `npiq_pump_panic` moved to XIP too (once per stop or panic).

## Cost

`make cost` (`tools/cost/render_cost.py`, `tape_part`), one block of 256 at its worst: armed, overdubbing at 200 %,
crossfading, a block of settings taken. Each function's frame loop is counted at its costliest iteration every
half-rate sample (the play: two heads read and crossfaded, the zone and the window, both heads moved, the
interpolator: 701 cycles; the record: 119) and its cheapest on the odd frames; the events of a block at most
(`tape_loop_start`, `tape_first_end`, `tape_erase_now`: out of line for that) once each.

| part | cycles a block | cycles/frame ×2 |
|---|---|---|
| `npiq_tape_begin` | 178 | 1.4 |
| `npiq_tape_play` | 91 132 | 712.0 |
| `npiq_tape_rec` | 17 572 | 137.3 |
| events | 105 | 0.8 |
| **TAPE** | | **851.5**: 851 % of `NPIQ_CYC_TAPE` (100) |

Reported, not a gate (plan 06-01; the M0 calibration decides, as for FM and CLOUD). TRACK 4's mono mix pass is in
MIX, its duck in PUMP (both count 4 TRACKS now). docs/BUDGETS.md "The TAPE".

## Aliasing

docs/ALIASING.md "Phase 6": the decimator passes; the clamp, the Hermite's images, the half-band's transition and
the varispeed fold are over the threshold, each with its cause and a costed remedy. The forward head first
started at D's fraction, which made the read at 100 % a low-pass (−13 dB at 10 kHz); T1 moved it to the integer 3.

## Demo

`make demo-tape` writes `build/demo-tape/`: the tape_beat stages (the first pass, the overdub at 50 %, 50 % speed,
reversed) and 60 s armed at dub 100 %, input 100 % (the clamp count printed).
