# The KIT

`core/voice/kit.c`, `core/voice/kit.h`. TRACK 0's sound: 8 mono percussion instruments, all synthesized
(no samples: HANDOFF §4), float, no libm, no allocation. The caller owns the `npiq_kit` (928 B on the target).

Each instrument is one voice. A new hit restarts it. Nothing is named after, or built to imitate, a classic
machine (HANDOFF §6): the voices are described by what they are.

## API

| Call | Where | What |
|---|---|---|
| `npiq_kit_init(k, seed)` | outside the render | defaults; the noise seeded from `seed` (same seed, same sound) |
| `npiq_kit_set_inst(k, inst, &set)` | outside the render, between blocks (RT-01) | store an instrument's settings, clamped; −1 for a bad instrument |
| `npiq_kit_use(k, settings)` | render, at a block start (the handover) | read the settings from the live pattern's `kit[8]` from the next hit on (NULL: the KIT's own) |
| `npiq_kit_reseed(k, seed)` | render, at a start | the noise from `seed` again: a start sounds the same every time |
| `npiq_kit_silence(k)` | render (a panic) | every sound fades out over 32 samples |
| `npiq_kit_trigger(k, inst, vel, cents)` | render, at the event's sample | start the instrument; `cents` is RICOCHET's rise or a lock. A closed hat chokes the open one: `npiq_kit_choke` then `npiq_kit_hit` |
| `npiq_kit_hit(k, inst, vel, cents)`, `npiq_kit_choke(k)` | render (the engine) | the two halves of the trigger, for a render that takes one voice at a time |
| `npiq_kit_kick(k, lr, n)` … `npiq_kit_click` | render (the engine) | one voice over n ≤ 256 frames, added into `lr`; one out-of-line function a voice, so `make cost` estimates each |
| `npiq_kit_render_voice(k, inst, lr, n)` | host, tests | one voice over any n (its `if` chain is a jump table on the target: not on the audio path) |
| `npiq_kit_render_add(k, lr, n)` | render | add n stereo frames into `lr` (interleaved); `lr` must not overlap `k` |
| `npiq_kit_tick(k, &l, &r)` | tests | one frame |

`host/seq_render` splits its block at each KIT event's offset: render every voice up to the event, trigger, go on.
The engine goes voice by voice instead, each cut only at its own hits (docs/CORE.md); both give the same sound,
bit for bit (`test_dense_kit`). In the engine the settings live in the pattern (`npiq_pattern.kit`), so an edit
reaches the KIT through the handover, never field by field under the render. The result is the same, bit for bit, in every block size.

## Instruments

Frequencies are at tune 0. Decay is the time to −60 dB; a voice ends at −120 dB (twice the decay).

| # | Instrument | Sound | Decay ms (min / max / default) | Pan | Color |
|---|---|---|---|---|---|
| 0 | kick | sine falling ×4 to 50 Hz in 45 ms, FM blip (ratio 2) of 10 ms | 50 / 2 000 / 450 | 0 | FM blip depth |
| 1 | snare | sines at 185 + 330 Hz (decay ½), noise band-passed at 3.2 kHz | 40 / 1 000 / 200 | 0 | noise share (default 60) |
| 2 | closed hat | 2-operator FM, 5.4 kHz × 1.4831, a little noise, high-passed at 7 kHz | 10 / 300 / 45 | +15 | FM index |
| 3 | open hat | the same, longer; choked by the closed hat | 50 / 2 000 / 450 | +15 | FM index |
| 4 | clap | noise band-passed at 0.7–1.8 kHz: 3 bursts 450 samples apart, then a tail | 50 / 1 500 / 250 (tail) | −10 | filter centre |
| 5 | low tom | sine falling ×1.7 to 92 Hz in 120 ms, softer blip | 50 / 2 000 / 350 | −25 | blip depth |
| 6 | high tom | the same to 148 Hz | 50 / 2 000 / 300 | +25 | blip depth |
| 7 | click | 2.8 kHz sine and noise | 1 / 30 / 5 | +30 | noise share |

**Settings** (`npiq_kit_set`), clamped when set and again at each hit:

| Setting | Range |
|---|---|
| tune | ±1 200 cents; with the hit's `cents`, held within ±2 400 |
| decay | the instrument's range above |
| level | 0–100 % |
| pan | −100 … +100 (the far side's gain falls linearly, the near side stays at 1) |
| color | 0–100, default 40: the one tone setting in the table above |

**Velocity:** amplitude = (vel / 127)², so velocity 64 gives a quarter.

**Building blocks** (`core/util/dspmath.h`): `npiq_sin_turn` (polynomial sine on a phase in turns), `npiq_exp2`
(round to an integer, then a degree-5 Taylor series on [−½, ½]: 0.006 cent worst error), `npiq_decay60` (the
per-sample factor for −60 dB in a given time). Filters are TPT state-variable filters (Simper 2013;
Zavalishin, *The Art of VA Filter Design* 2.1.0, ch. 4), prewarped with g = sin(πw) / sin(π(½ − w)), so the
cutoff is exact without `tan`. Frequencies are held below 0.45 Fs.

## Retrigger and choke

- **Retrigger.** A hit on a sounding voice starts the new sound at once and fades the old sound's last value out
  over 32 samples (`FADE_N`). A retrigger never steps further than ×1.3 a fresh hit's largest step (worst
  measured ×1.26).
- **Choke.** The closed hat fades the open hat out the same way.
- **Same sample.** Events on one sample come in instrument order (docs/SEQ.md), so a closed and an open hat on
  the same step: the closed hat chokes, then the open hat starts. The open hat sounds.

## Headroom

Each instrument has a **ceiling**: its peak at level 100 and velocity 127. Each voice's raw signal is clamped
to ±1 before the ceiling is applied.

| kick | snare | hats (each) | clap | toms (each) | click | sum |
|---|---|---|---|---|---|---|
| 0.25 | 0.15 | 0.07 | 0.11 | 0.10 | 0.05 | **0.90** (`NPIQ_KIT_PEAK`) |

So all 8 instruments hit on the same sample cannot clip: the KIT's output stays within ±0.9 before the
mix. Measured worst over every instrument and setting at maximum: 0.729.

## Silence and numbers

- A voice that has died away is off: exact zeros, its filter state cleared. All voices idle → the KIT adds
  exactly nothing.
- No subnormals (RT-02): envelopes are flushed to 0 below 1e-20 after each chunk of at most 256 frames. The
  fastest decay that reaches the flush falls under 2 decades in a chunk, far from FLT_MIN (1.2e-38), and 1e-20
  is under the resolution of every sum it enters, so the flush changes no output bit. `test_no_subnormal` checks
  every state and output for 5 s at the longest decays, in blocks of 1, 256 and 1 000.

## Proofs (`tests/test_kit.c`)

| What | Measured |
|---|---|
| kick pitch falls | 171 → 50 Hz (×3.4; measured at color 0, so the FM blip doesn't skew the first half cycle) |
| velocity, cents | 64/127 → 0.254 (expected 0.254); +1 200 cents → ×1.998 |
| snare | tone peak 183 Hz, 24.7 dB above the noise floor; 48 % of the energy above 2 kHz |
| hats | 100 % of the energy above 5 kHz |
| clap | 3 bursts |
| click | −131.9 dB at 10 ms |
| toms | 92 / 148 Hz (×1.61) |
| headroom | ceilings sum 0.90; worst peak 0.729 |
| silence | idle after 4.1 s at the longest decays; output exactly 0 |
| settings | every out-of-range value clamped; no NaN or Inf |

**Golden:** `tests/golden/kit_beat.sha256` (the "beat" scenario, 10 s): the same on gcc and clang and in every
block size (`tests/check_seq_blocks.sh`). `make demo-kit` writes each instrument, `beat.wav` and `rico.wav` to
`build/demo/` for listening.

## Cost

**About 1 180 cycles a frame** (model), all 8 voices on, every path counted; 2 360 with the ×2 factor, against
`NPIQ_CYC_KIT` = 2 640 (2 460 until 03-03). The derivation and the rebalances are in docs/BUDGETS.md. Code: 11.1 KB of
`.text`.

`npiq_kit_hit` costs **448 cycles** on its costliest path (the instrument chosen by an `if` chain since 03-03: a
`switch` compiled to a jump table the cost tool cannot follow), once a KIT event. Since 03-03 the line is 2 640: it
also carries the hits and the per-voice cuts. The engine's whole render is in docs/BUDGETS.md, "The render".

Each voice is its own function (no `switch` in the render), each renders its chunk in two
loops (the crossfade, then the rest), and the state that changes every sample lives in a local copy, so the
compiler keeps it in registers.

## Limits

- Aliasing is not treated: the hats' FM sidebands reach past Nyquist and fold, at every setting. With the defaults,
  fc + 3 fm and fc + 4 fm fold to 14.7 and 6.7 kHz and |fc − 4 fm| to 17.5 kHz. The demo's peak near 18.6 kHz is
  |fc − 3 fm|, a sideband reflected at 0 Hz, not an alias. Nothing folds below 2 kHz (−84 dBFS at most). Measured
  in docs/ALIASING.md (plan 04-09). 4× oversampling would cost about 2 360 cycles a frame at ×2, so the verdict is to
  accept, as by ear in 03-02.
- Settings change between blocks only, through the pattern handover (RT-01, closed in 03-03).
