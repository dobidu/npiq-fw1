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
- flags: fill, and RICOCHET (the hit throws a ball: "RICOCHET" below).

**A TRACK** has length 1–64, divisor, DRAG (tenths of ms), JITTER (0–100 %), seed, fixed or live, and up to
16 param-locks, and its own chance (FM, CLOUD and TAPE; 03-06). The KIT also has, per instrument, a DRAG added to
the TRACK's, a JITTER added to the TRACK's (the sum held at 100 %), and a chance (03-06). A chance is stored as
`drop` = 100 − chance, so a zeroed pattern plays every note; the default is chance 100 (`drop` 0).

| Divisor | 1/32 | 1/16T | 1/16 | 1/8T | 1/8 | 1/4 |
|---|---|---|---|---|---|---|
| ticks per step | 48 | 64 | 96 | 128 | 192 | 384 |

**The pattern** (`npiq_pattern`, 03-03) holds all of it: the 4 TRACKS, the KIT's DRAG and RICOCHET per
instrument, its JITTER and chance per instrument (03-06), and the KIT's sound settings, 2 544 B on the host. The sequencer only points at one
(`npiq_seq.pat`); the engine keeps two and hands them over at a block start (docs/CORE.md). `npiq_seq` is
3 360 B on the host. `npiq_seq_restart` and `npiq_seq_stop` are the transport; `npiq_seq_planned_dev` gives the
DEVIATION a step will be played at without JITTER (the scheduler's own code), which the STAGE draws.

## SCENES (plan 07-01, `core/seq/scene.[ch]`)

A **SCENE** is the complete state of the three DEVIATIONS plus the mutes. There are two, A and B, and a **morph**
from 0 (A) to 100 % (B). `npiq_scene` (44 B):

| Field | What | Range |
|---|---|---|
| `drag10[4]` | each TRACK's DRAG, tenths of ms | the app holds it within half a step |
| `kit_drag10[8]` | each KIT instrument's DRAG | the sum with the KIT's within half a step |
| `jitter[4]`, `kit_jitter[8]` | JITTER, % | 0–100 |
| `cents[4]` | the PITCH DEVIATION, cents | ±50, FM and CLOUD only (KIT and TAPE: 0) |
| `wear` | the master WEAR macro, % | 0–100 |
| `mutes` | a bit per TRACK | bits 0–3 |
| `version`, `pad` | 1, 0 (07-02 stores SCENES) | |

RICOCHET, the sound, the sends, the PUMP and the TAPE's settings are not part of a SCENE.

- `npiq_scene_take(s, p)`: the pattern's values, clamped.
- `npiq_scene_apply(a, b, m, p)`: writes the morph into the pattern. Each number is `a + round((b − a) × m / 100)`,
  rounded half away from zero, in 32-bit integers: exactly A at 0 and B at 100, monotone between. The mutes are A's
  under 50 % and B's from 50 % (`npiq_scene_near_b`). It writes those fields and nothing else; applying twice
  changes nothing.

UI side only (XIP): the app calls it between `npiq_edit_begin` and `npiq_edit_publish`, never the render. A
control edits the nearest SCENE and the handover applies both. It applies them again after anything that writes a
field a SCENE owns (a whole PITCH, SIGNAL or master block) and after a div or length change. Then it holds each
TRACK's DRAG within half a step at its div, and each KIT instrument's within the KIT's. At boot A = B = the
pattern, morph 0, so nothing changes until a control does.

## Scheduling (`npiq_seq_block`)

A block is split into chunks of at most 1 024 samples, and the tempo is taken at the block's start. For each
chunk:

1. **Schedule.** For each TRACK, schedule every step whose **earliest possible time**, its grid sample less half
   a step, falls inside the chunk. So an event may land up to half a step before its grid sample (lookahead),
   and it is never late.
2. **Chance, then offset.** For each instrument the step plays (the step's own probability and condition already
   passed), its chance is rolled (below); a skipped instrument makes no hit, throws no RICOCHET ball and cuts none.
   Then:
   ```
   offset = clamp(DRAG_track + DRAG_instrument, ±½ step) + JITTER(min(100, JITTER_track + JITTER_instrument)) + time lock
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

**The event** (16 B) carries its sample offset in the block, TRACK, instrument, step, note, velocity, the
DEVIATION applied in samples (`dev`, for the STAGE), and for a RICOCHET bounce its number (`bounce`, 0 for the
step's own hit) and pitch offset (`cents`). It is kept at 16 B so the target compiler copies it inline: at 20 B
it called `memcpy`, which core/ must not link.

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
| chance (03-06) | (seed, TRACK + instrument, step, loop), own salt | as probability, per instrument; not drawn at 100 % |

**The JITTER offset** is the hash's top 12 bits spread over ±(JITTER % × ½ step). JITTER 0 gives exactly 0.

**Probability** always varies with the loop; otherwise 50 % would mean the same half of the steps forever.
The seed makes the whole run repeatable.

**Chance** (03-06) is rolled after the step's probability and condition, with its own salt, so it never moves the
step's decision or another instrument's: a step at 50 % and a clap at 60 % play the clap in 30 % of the loops. The
roll is `((h >> 8) × 100) >> 24` against `drop` (no divide; each of 0..99 gets 2^24/100 ± 1 inputs). Chance 100
draws no hash, so a pattern without chances plays exactly as before (the goldens). Live notes (KEYS) never pass
through it. Tests: `test_inst_chance` (10 000 loops within 2 points, the product rule, block independence),
`test_inst_chance_rico` (a skipped hit neither cuts nor throws a ball), `test_inst_jitter` (reach =
min(100, TRACK + instrument), other instruments' offsets untouched).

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

## Start at a tick (plan 07-04)

`npiq_seq_restart_at(s, T)` starts at tick T (an SPP position: 96 ticks a sixteenth) as a run from 0 stands at T for
what comes next:
- the clock's tick T falls on this sample;
- each TRACK's next step is the first whose grid is at or after T: k = ⌈T / its ticks a step⌉, next_grid k × tps, k
  steps done, position k mod its length, loop k / its length.

Its hashes (seed, TRACK, step, loop), conditions and polymeter are therefore those of the run from 0. One division a
TRACK at a start, XIP.

Not replayed:
- RICOCHET balls thrown before T;
- a step whose grid is before T but whose DRAG falls after it.

TRACK 4's loop start waits for its next step 0. `tests/test_start.c` checks ticks 96, 480, 1 632, 6 144, 31 968 and
100 (off the grid) against a run from 0, on a polymeter of 16, 12 (1/16T), 7 (1/8) and 5 (1/32) with JITTER and
DRAG. Every step matched track, instrument, note, velocity, step and DEVIATION, its grid within one sample (the
clock's sub-sample phase at T).

## RICOCHET

A step with the RICOCHET flag throws a **ball** from its hit: the voice repeats with gaps that follow a body
bouncing under gravity, each bounce weaker than the one before (HANDOFF 5.2).

**Physics.** A body dropped so that it lands at the hit with speed v bounces up and lands again after
t₁ = 2v / g. With restitution r, each bounce leaves at r times the speed it landed with, so each gap is r times
the previous one: tₖ = t₁ · rᵏ⁻¹. The gaps shrink geometrically and the ball comes to rest (a sum of
t₁ / (1 − r)).

**Settings** (`npiq_rico`, per voice: one per KIT instrument, one per other TRACK). They are clamped on write and
on read.

| Setting | Range | Meaning |
|---|---|---|
| `grav` | 1–100 | gravity, about m/s²: the first gap is 2 000 / grav ms (10 → 200 ms) |
| `bounce` | 1–95 % | restitution r |
| `count` | 1–16 | bounces after the hit, at most |
| `decay` | 0–100 % | velocity lost each bounce |
| `rise` | ±1 200 cents | pitch change each bounce (k × rise on bounce k) |
| `dir` | normal / inverted | normal: gaps shrink (the ball accelerates); inverted: the same gaps in reverse order |

**Integer form.** All time is in samples × 128 (Q7), so nothing drifts and nothing depends on the block size.
- First gap, in exact integers: `I1_q7 = (2·192 000 000 + 17·grav) / (34·grav)`, which is
  `round(2 · Fs · 128 / grav)` with Fs = 24 MHz / 544. grav 10 gives 1 129 412 (200 ms).
- Restitution: `r_q8 = (256·bounce + 50) / 100`; bounce 95 gives 243.
- Next gap: `gap = (gap · r_q8) >> 8`, at most 16 times; the bounds are checked at compile time.
- Bounce k sounds at `t0 + ((cum_k + 64) >> 7)`, where cum_k is the sum of the first k gaps: the rounding never
  accumulates.
- **Rest.** A gap under 2 ms (`NPIQ_RICO_MIN_GAP`, 88 samples) ends the ball early: below that it would be a
  buzz, not bounces.
- **Inverted** computes the n gaps, then reverses them.
- **Velocity:** `vel8 = (vel8 · keep16) >> 16`, with keep16 = round((100 − decay) % × 65 536), and the event's
  velocity is vel8 rounded, at least 1. No division per bounce.
- **Pitch:** `cents = k · rise`, carried in the event; the voice adds it to its tune (the KIT clamps the sum
  to ±2 400).

**One ball per voice** (8 KIT instruments + TRACKS 1–3 = 11). Any new hit on a voice, a RICOCHET step or not,
cuts that voice's ball: the bounces at or after the hit never sound. The ball is thrown and cut **at emit
time**, in time order, so a cut is the same whatever the block size. The merge emits the queues' heads and the
balls' next bounces earliest first; ties go: queue before ball, then TRACK, then voice. A hit that throws a
ball is marked inside the queue with `bounce = NPIQ_BOUNCE_THROW` and emitted with `bounce = 0`.

**Proofs** (`tests/test_seq.c`, `tests/check_onsets.py --rico`):

| What | How |
|---|---|
| timing | the "rico" scenario on audio: every bounce onset within ±1 sample of an oracle in exact fractions; each gap within ±1 sample of I1 · rᵏ (worst 0.58 and 0.68 samples) |
| intensity | amplitudes never rise along a ball; decay 0 keeps the velocity; rise gives k · rise cents |
| cut | a hit cuts the ball, also with a −60 ms time lock moving the hit in front of a bounce |
| tempo and wrap | the bounces don't follow the tempo (a body falls in seconds, not beats); counter wrap gives the same events |
| safe settings | every out-of-range setting is clamped; extremes never overflow (static asserts) |
| block independence | "beat" and "rico" give the same events in every block size |
| the figure is the ball (03-07) | `npiq_rico_gaps` is the gap rule `ball_hit` runs (shared inline helpers, one copy): for 2 000 random settings one RICOCHET hit sounds bounce k at t0 + ((g0 + … + g(k−1) + 64) >> 7) exactly, with the `npiq_rico_keep16` velocities, up to the longest ball (22.3 s); and every grav × bounce × count × dir equals an oracle written from this page (2 452 gaps at the 2 ms edge) |

`npiq_rico_gaps(r, gap)` and `npiq_rico_keep16(decay)` (03-07) give the UI the same numbers the render plays, for
TIME's RICOCHET figure: they clamp first, as the render does.

## Proofs

| AC | How |
|---|---|
| AC-04 DRAG | the event log (kick on the grid, snare +882 ± 1), and **on audio**: `host/seq_render` writes one click per event, and `tests/check_onsets.py` finds the onsets and compares them with a grid it computes itself in exact fractions. Over 30 s: 61 kicks, error 0; 30 snares at +19.992 ms, error 0 |
| AC-05 JITTER | fixed seed: loop 2 = loop 1 on all 16 steps; live: differ; JITTER 0 = 0; uniform in quarters |
| AC-07 polymeter | 16 × 5 meet at step 80; every divisor's steps sit on the exact grid |
| block independence | the full "beat" scenario gives the same events in blocks of 1, 7, 64, 256, 1 000, 4 096 and random, in the test and in `seq_render`'s CSV |
| counter wrap | the tick counter crossing 2³² gives the same events |

## Cost

**About 109 cycles a frame** (model) with RICOCHET's worst case, 218 with the ×2 factor, against `NPIQ_CYC_SEQ`
= 220 (moved from 120 in 03-02; the loop bounds re-mapped in 03-03, same result). The derivation is in docs/BUDGETS.md, "Result for the sequencer".

## Limits

- The tempo is taken once a block; a change mid-block waits for the next block.
- No external clock or MIDI (phase 7).
- Every setting reaches the render through the pattern handover (RT-01, closed in 03-03).
