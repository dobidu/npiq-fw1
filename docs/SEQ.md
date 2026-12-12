# The clock and the sequencer

`core/clock` and `core/seq` hold TIME DEVIATION, the heart of npiq (HANDOFF 5.2). From patterns and DEVIATION
settings they produce note events at exact sample positions inside each audio block. The voices that play
the events come in 03-02, and the engine and app wiring in 03-03.

Everything here is integer arithmetic: no float, no 64-bit product, no allocation, no global state. Every
random choice is a hash of its inputs, so the events never depend on how time is cut into blocks.

## The clock (`core/clock`)

There are 384 ticks per beat, at Fs = 24 000 000 / 544 Hz (the FM-1's rate). With the tempo in hundredths of a
BPM (`bpm100`, 2 000..30 000), ticks per sample is:

```
bpm100 / 100 × 384 / 60 / (24 000 000 / 544)  =  bpm100 × 17 / 11 718 750        (gcd 12 288)
```

So `inc = bpm100 × 17` and `DEN = 11 718 750` describe every tempo exactly.

**Tick T** falls on the first sample at or after its exact time:

```
sample(T) = ceil(T × DEN / inc)
```

**The state** is `u`, the part of a tick still to go, in units of 1/DEN tick (1 ≤ u ≤ DEN). It does not depend
on the tempo. Each sample uses up `inc` units:
- tick `tick + j` is `floor((u − 1 + j × DEN) / inc)` samples ahead;
- 32 bits are enough for j ≤ 340, which a compile-time assert checks.

**A tempo change** replaces `inc` and keeps `u`, so the position in the beat is exact. The time left to the next
tick scales by old ÷ new.

**Tests** (`tests/test_seq.c`):
- every tick's sample equals the 64-bit oracle over 10⁶ samples, at 11 tempi from 20 to 300 BPM;
- the tick positions are the same in blocks of 1, 7, 64, 256, 1 000, 4 096 and random sizes;
- a tempo change places the next tick as above.

## Data (`core/seq/pattern.h`)

**Four TRACKS.** TRACK 0 is the KIT. Each TRACK has a pattern of up to 64 steps.

**A step** has:
- on;
- the KIT instruments it plays (a bit mask: several at once, e.g. kick and snare);
- note, velocity;
- probability (0–100 %);
- a condition A:B;
- flags: fill, and RICOCHET (reserved for 03-02).

**A TRACK** has length 1–64, divisor, DRAG (tenths of ms), JITTER (0–100 %), seed, fixed or live, and up to
16 param-locks. The KIT also has a DRAG per instrument, added to the TRACK's.

| Divisor | 1/32 | 1/16T | 1/16 | 1/8T | 1/8 | 1/4 |
|---|---|---|---|---|---|---|
| ticks per step | 48 | 64 | 96 | 128 | 192 | 384 |

The struct is 4 656 B on the target. It goes into `npiq_engine` in 03-03, within `NPIQ_RAM_ENGINE_MAX`.

## Scheduling (`npiq_seq_block`)

A block is split into chunks of at most 1 024 samples, and the tempo is taken at the block's start. For each
chunk:

1. **Schedule.** For each TRACK, schedule every step whose **earliest possible time**, its grid sample less half
   a step, falls inside the chunk. So an event may land up to half a step before its grid sample (lookahead),
   and it is never late.
2. **Offset.** For each instrument the step plays:
   ```
   offset = clamp(DRAG_track + DRAG_instrument, ±½ step) + JITTER + time lock
   offset = clamp(offset, ±½ step)
   ```
   Half a step is measured at the current tempo and divisor.
3. **Queue.** The event goes into the TRACK's queue: a 32-entry ring in time order, holding absolute sample times.
   - Each instrument's events stay in order even across a tempo jump: an event is never placed before that
     instrument's previous one.
   - An event that would fall before sample 0 (a negative offset on the very first step) is placed at 0 and
     counted in `late`.
   - A full queue counts in `dropped`. The tests require 0.
4. **Emit.** The events inside the chunk come out in time order. Ties go in TRACK order, then in the order they
   were scheduled.

**The event** carries its sample offset in the block, TRACK, instrument, step, note, velocity, and the DEVIATION
applied in samples (`dev`, for the STAGE).

**DRAG in samples:** `round(ms10 × 75 / 17)`, since Fs ÷ 10 000 = 75/17. For example, 20 ms is 882 samples.

## Randomness

`npiq_hash32` (`core/util/hash.h`) is an xorshift-multiply finaliser written here. Its shifts and its two odd
multipliers are the "lowbias32" numbers Chris Wellons published (hash-prospector). They are constants, not
code, so the licence list is unchanged. Test: flipping one input bit flips 15.5–16.5 of the 32 output bits on
average.

| Decision | Hash of | Result |
|---|---|---|
| JITTER, fixed seed | (seed, TRACK + instrument, step) | the same offsets every loop: "repeatable human" |
| JITTER, live seed | (seed, TRACK + instrument, step, loop) | new offsets every loop: "alive" |
| probability | (seed, TRACK, step, loop) | a new decision every loop; repeatable from the start |

**The JITTER offset** is the hash's top 12 bits spread over ±(JITTER % × ½ step). JITTER 0 gives exactly 0.

**Probability** always varies with the loop; otherwise 50 % would mean the same half of the steps forever.
The seed makes the whole run repeatable.

## Conditions, fill, locks

- **A:B** plays on loop A of every B: `loop mod B == A − 1`. B = 0 means always. The loop counts that TRACK's
  passes through its own length.
- **Fill** steps play only while `fill` is on.
- **Locks:** up to 16 a TRACK, each `(step, parameter, value)`.
  - A lock on the same step and parameter replaces the old one; a 17th lock is refused, and nothing is
    overwritten.
  - The **time** lock (tenths of ms) moves its step within ±½ step: the step lock of HANDOFF 5.5.5.
  - The **velocity** lock sets the velocity.

## Polymeter

Each TRACK has its own length and divisor. Tracks of 16 and 5 steps meet again at step 80 and not before
(AC-07, from the event log).

## Proofs

| AC | How |
|---|---|
| AC-04 DRAG | the event log (kick on the grid, snare +882 ± 1), and **on audio**: `host/seq_render` writes one click per event, and `tests/check_onsets.py` finds the onsets and compares them with a grid it computes itself in exact fractions. Over 30 s: 61 kicks, error 0; 30 snares at +19.992 ms, error 0 |
| AC-05 JITTER | fixed seed: loop 2 = loop 1 on all 16 steps; live: differ; JITTER 0 = 0; uniform in quarters |
| AC-07 polymeter | 16 × 5 meet at step 80; every divisor's steps sit on the exact grid |
| block independence | the full "beat" scenario gives the same events in blocks of 1, 7, 64, 256, 1 000, 4 096 and random, in the test and in `seq_render`'s CSV |
| counter wrap | the tick counter crossing 2³² gives the same events |

## Cost

**About 35 cycles a frame** (model), 70 with the ×2 factor, against `NPIQ_CYC_SEQ` = 120. The derivation is in
docs/BUDGETS.md, "Result for the sequencer".

## Limits

- The tempo is taken once a block; a change mid-block waits for the next block.
- No external clock or MIDI (phase 7), and no RICOCHET yet (03-02).
