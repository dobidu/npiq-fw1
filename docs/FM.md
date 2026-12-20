# FM — the FM TRACK's voice (`core/voice/fm.{h,c}`)

Plan 04-02. Our own 4-operator FM (phase-modulation) voice and its pool. No engine plays it yet; the engine plan
(04-03) wires it to the FM TRACK. The pitch comes from the pitch core ([PITCH.md](PITCH.md)): one `npiq_pmod` a voice,
so TUNING, DRIFT, glide and vibrato act on the voice's base pitch and every operator follows it.

## Settings (`npiq_fm_patch`)

Per operator (1..4):

| setting | range | meaning |
|---|---|---|
| coarse | 0..31 | frequency ratio: 0 = ×0.5, n = ×n |
| fine | 0..99 | + fine % of the coarse ratio |
| detune | −50..+50 | cents |
| level | 0..99 | amplitude 2^((level − 99) / 8); 0 = off |
| vel_sens | 0..7 | gain in dB = −(s / 7) × 40 × (127 − vel) / 126 |
| attack | 0..10 000 ms | linear in amplitude; 0 = full at the note's own sample |
| decay | 0..10 000 ms | full to sustain, exponential (a straight line in dB) |
| sustain | 0..99 | same curve as level; 0 = the decay falls to silence |
| release | 0..10 000 ms | time to fall 60 dB, exponential |

Per patch:

| setting | range | meaning |
|---|---|---|
| alg | 0..7 | the graph, below |
| fb | 0..7 | feedback on operator 4 |
| mode | poly, mono | play mode |
| level | 0..99 | the voice's output, same curve |
| table, ref | 0..15, 0..11 | TUNING table and its reference pitch class |
| pmod | | DRIFT, glide, vibrato ([PITCH.md](PITCH.md)) |
| bandlimit | 0, 1 | the band cap ("Aliasing", below); on in the default patch (Carlos, 2026-12-18) |

`npiq_fm_patch_clamp` brings every field into range and returns how many it changed.

`npiq_fm_patch_init` writes the default patch: every operator silent (level 0, ratio 1), algorithm 0, no feedback,
poly, voice level 99, 12-TET on C, the band cap on, pitch modulation off. A sound starts from it.

Velocity: `npiq_fm_vel[v]` (128 entries, generated with the sine) is the gain at sensitivity 1. At sensitivity s a
note takes its s-th power, by up to three multiplies.

## The 8 algorithms

"a→b" means a modulates b. Carriers are in brackets. Operator 4 has the feedback.

| alg | graph | carriers |
|---|---|---|
| 0 | 4→3→2→[1] | 1 |
| 1 | 4→2, 3→2, 2→[1] | 1 |
| 2 | 4→3→[1], 2→[1] | 1 |
| 3 | 3→2→[1], 4→[1] | 1 |
| 4 | 4→[3], 2→[1] | 2 |
| 5 | 4→[1], 4→[2], 4→[3] | 3 |
| 6 | 4→[3], [2], [1] | 3 |
| 7 | [1] [2] [3] [4] | 4 |

The carriers are summed and scaled by 1 / (carrier count), so every algorithm has the same peak.

A modulator at full level (99, envelope 1, full velocity) moves its target's phase by `NPIQ_FM_INDEX_MAX` = 2 turns.

## Feedback

Feedback k (1..7) moves operator 4's phase by 0.3 × 2^(k − 7) turns times the mean of its last two outputs; 0 is
off. Averaging the last two outputs is the usual cure for feedback "hunting". The 0.3 turn was measured
(test_feedback):
- with the mean, the tone stays a clean saw-like spectrum up to 0.3 turn and turns to noise from 0.35 turn;
- without the mean, it turns to noise from 0.2 turn.

## Envelopes and pitch: the 32-sample tick

The voice runs on the pitch core's control tick, every 32 samples.
- At each tick, every operator gets a level and a per-sample multiplier for the next 32 samples.
  - Attack ramps linearly in amplitude.
  - Decay and release are exponential: one constant multiplier per sample.
- A note starts on its own sample: the envelope's first value is the value at that sample, worked out by formula
  from the tick start. A note in the middle of a tick is not moved to the tick.
- The phase step of every operator is the voice's pitch × its ratio. It is held for a tick, so a glide or vibrato
  moves in tick-sized steps, with the phase continuous. A note takes its new step from its own sample. The pitch
  modulation runs once a tick (`npiq_pmod_hold`, [PITCH.md](PITCH.md)).
- Operators render one at a time over a tick segment: six small loops (no modulation, modulated, feedback; writing
  or adding). Modulators go into two scratch buffers of 32, carriers add straight into the output. A crossfade
  renders the voice into a third buffer and fades it in; the segment ends where the crossfade ends, so every sample
  is summed the same way at any block size.
- Levels below 1e-20 become 0. A voice whose every carrier has finished its release goes idle and costs one check.

Output is bit-identical for any block size (block cuts never change a value).

## Play modes and stealing

**Poly.** One voice a note. A note already sounding is restarted in its own voice. Otherwise an idle voice takes
the note; if there is none, the voice with the oldest note is stolen. A restarted or stolen voice's old sound fades
over 32 samples (`NPIQ_FM_XFADE`), so there is no click. Its step is at most the new note's first step plus
2 × peak / 32 (test_steal).

**Mono-legato.** One voice; last-note priority over a stack of 8 held notes.
- A note while another is held: legato. Only the pitch moves, with a glide if `glide_ms` > 0; envelopes and phases
  go on.
- Releasing the top note glides back to the newest note still held. Releasing the last held note releases the
  voice.
- A 9th held note pushes out the oldest (counted in `dropped`); its later note-off counts as `stray`.
- A note after all are released starts fresh, crossfading over 32 samples.

Changing the mode stops every voice, each with the 32-sample fade.

## Events and the render

`npiq_fm_render(fm, ev, nev, n, out)` adds n samples into `out` (never overwrites). Up to `NPIQ_FM_EV_MAX` = 12
events (note-on, note-off) are applied at their sample offsets. Nothing is dropped silently:
- an event out of order is applied at the current position and counted in `late`;
- a bad note, a velocity of 0 or above 127, an offset ≥ n, an unknown type, or events past 12 are counted in
  `refused`;
- a note-off for a note not held is counted in `stray`.

`npiq_fm_set_patch` and the events run only in the render context, between renders (docs/CORE.md, "FM voice").
In the engine (04-03) TRACK 1 feeds them: steps with a one-step gate, live notes and key-ups, a factory patch at
most once a block (docs/CORE.md, "FM TRACK").

## The sine

A table of 1 025 points of sin(2πi/1024), read with linear interpolation (`core/voice/fm_sine.c`, generated by
`tools/tables/gen_fm_sine.py`, 4 100 B rodata). Both methods were measured on the same voice:

| method | max error | worst harmonic | voice, cycles/frame |
|---|---|---|---|
| `npiq_sin_pi` (polynomial) | 1.09e-3 | −63.5 dB | 216.7 |
| table, linear | 3.8e-5 | −120.4 dB | 190.3 (150.0 after the later work) |

The table won on both accuracy and cost. On the device it is read from XIP flash, and cache misses are not in the
cost model, so the M0 calibration checks it.

## Aliasing

Measured on the voice itself with `make alias-fm` (needs numpy; report in
`.paul/phases/04-fm-cloud-e-desvio-de-tom/04-02-EVIDENCE.md`).
- **Without a cap**, FM folds wherever the modulation index is high relative to the room above the note. Signal
  to alias falls to −16 dB:
  - the full 4-operator stack at any note;
  - ratio 7 from note 84;
  - ratio 14 from note 60.
- **With the band cap** (`bandlimit` = 1), each note scales every modulation index and the feedback by one factor
  s ∈ [0, 1], chosen so that Carson's bandwidth, taken through the graph, stays under 0.45 Fs. It is worked out per
  patch as a 17-step table; a note does a binary search.
  - cost: +184 cycles a note, 0 a sample;
  - result: every measured case at ≥ 73 dB, except operator 4 as a carrier with feedback 7 (saw-like; 37.5 dB at
    note 96), which Carson's rule does not bound;
  - the trade: high notes on bright patches get duller, down to a plain sine when nothing fits.
- **The feedback residual is accepted** (Carlos, 2026-12-18): operator 4 as a carrier at feedback 7 keeps its
  37.5 dB at note 96. Feedback that high is meant to sound noisy; the cap does not touch it.

## The patch in the pattern (plan 04-08)

The FM TRACK's patch can live in the pattern (`npiq_fm_sound`, docs/CORE.md "Sound per TRACK"): own 0 plays the
factory patch chosen with SEL + ALGORITHM, own 1 the pattern's own patch, edited on the SOUND screen (EDIT). The
engine applies a changed patch at a call's start, once. **An edit acts at each voice's next note**: a voice copies
the prepared patch when its note starts, so a sounding note keeps its sound to its end. A filter or level sweep on a
held note is not heard until the next note; making some settings act at once would change the voice's DSP and cost,
and is not in this plan.

## Cost and RAM

`make cost` (tools/cost/fm_cost.py composes the measured parts). Results from the target compiler, after the
04-02 cost round (Task 4):

| | cycles/frame | ×2 |
|---|---|---|
| one voice, worst algorithm (5) | 119.9 | 239.8 |
| one voice, 12 events a block | 281.4 | 562.8 |
| 2 voices, 12 events a block | 423.4 | 846.8 |
| 6 voices, no events | 721.1 | 1 442.1 |

Before the round, one voice was 150.0 (300.1). The FM line is `NPIQ_CYC_FM` = 230 (×2 included). The voice count
and the line are the 04-02 checkpoint's decision; see [BUDGETS.md](BUDGETS.md).

RAM on the target:
- `npiq_fm_voice` 436 B;
- the pool `npiq_fm` 3 312 B (6 voices, statically bounded at 4 096);
- code (`fm.o` .text) 7 300 B;
- the sine table 4 100 B and the velocity table 512 B of rodata.

## Hearing it

`make demo-fm` writes into `build/fm/`:
- `algos.wav`: the 8 algorithms on C3;
- `bass.wav`, `bell.wav` (inharmonic ratios);
- `lead.wav`: mono-legato, 300 ms glide, delayed vibrato;
- `chord.wav`: poly chords in the just table, DRIFT 15 cents;
- `fb.wav`: feedback 0 → 7, a new note at each step, since a patch reaches a voice at its next note;
- `alias.wav`: a bright patch on C4–C7, without and then with the band cap.

Every file opens with a lone-sine probe; `tests/check_fm_wav.py` checks it within 1 cent, and checks that no file
clips and no segment is silent. `make test` runs the probes on gcc and clang.
