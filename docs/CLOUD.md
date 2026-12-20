# CLOUD — the CLOUD TRACK's voice (`core/voice/cloud.{h,c}`)

Plan 04-04. N band-limited oscillators (saw or pulse) in unison, spread in cents around the note, each with its own
DRIFT. Their sum goes through one resonant low-pass (a TPT state-variable filter). An amplitude envelope and a filter
envelope run on the 32-sample control tick. HANDOFF 5.1 ("detuned oscillators in unison with DRIFT per voice +
filter; long attack and release") and 5.3 ("detuned unison on CLOUD, spread in cents").

The engine plays it on the CLOUD TRACK since plan 04-06 (docs/CORE.md, "CLOUD TRACK": routing shared with the FM,
patch choice, gate, seed). The pitch comes from the pitch core
([PITCH.md](PITCH.md)): one `npiq_pmod` a voice for the note (TUNING, glide, vibrato), and one DRIFT walk an
oscillator.

## Settings (`npiq_cloud_patch`)

| setting | range | meaning |
|---|---|---|
| amp, flt | | two envelopes: attack, decay, release 0..10 000 ms; sustain 0..99 (the FM's curves, [FM.md](FM.md)) |
| tune | −1 200..+1 200 | cents, on every oscillator |
| wave | saw, pulse | |
| width | 5..95 % | pulse width |
| osc | 1..2 | oscillators a voice (`NPIQ_CLOUD_OSC_MAX`: 2 by cost, the 04-04 checkpoint) |
| spread | 0..100 | cents, the whole spread |
| cutoff | 0..127 | as a MIDI note's pitch (69 = 440 Hz) |
| reso | 0..99 | k = 1 / Q from 2 (no peak) down to 0.05 (Q 20, +26 dB at the cutoff) |
| fenv | −96..+96 | semitones: the filter envelope's reach |
| key | 0..100 % | how far the cutoff follows the note |
| level | 0..99 | output, 2^((level − 99) / 8); 0 = off |
| vel_sens | 0..7 | the FM's velocity curve (below) |
| table, ref | 0..15, 0..11 | TUNING table and its reference pitch class |
| phase_reset | 0, 1 | phases to 0 at a note (default 0: free-running) |
| pmod | | glide and vibrato on the note; DRIFT depth and rate on every oscillator |

`npiq_cloud_patch_clamp` brings every field into range and returns how many it changed. `npiq_cloud_patch_init`
writes the default patch: one saw, filter open, level 99, no envelope times but a 300 ms release, no DRIFT.

**Factory patches** (`core/voice/cloud_patches.c`): OFF (the default at level 0, silent), WARM, GLASS, DARK, BREATH,
each with 2 oscillators (WARM had 3 and DARK 4 before the checkpoint).
They are a starting point; Carlos tunes them by ear.

## Unison

Oscillator i of n sits at `−S/2 + S·i/(n − 1)` cents from the note (`npiq_cloud_spread`); one oscillator sits on
the note. The note's pitch is TUNING's: the measured worst error is **0.0161 cents** over notes 36..100, tables 0–3
and a user table (`test_unison_pitch`; project AC-08 asks for ±1 cent).

The mix gain is 1/√N, so the sum of N uncorrelated oscillators keeps the level of one.

**Phase policy: free-running.** Each oscillator's phase starts from its own seeded random value and is not reset on
a note-on, so a retrigger has no click and N oscillators never start in phase (no loud attack spike). The patch flag
`phase_reset` resets every phase to 0 at a note, for a hard, repeatable attack.

## DRIFT per oscillator

Each oscillator has its own DRIFT walk: two one-pole low-passes over seeded noise and a soft limit, with the
voice pmod's coefficients (depth and rate). The voice's own pmod runs with DRIFT 0, so DRIFT 0 gives exactly the
unison pitch. Oscillator seeds come from the voice seed (`seed ^ 0x9E3779B9·(i+1)`), so a fixed seed repeats.

This is deviation D1 of plan 04-04: a walk reusing pmod's coefficients instead of a full `npiq_pmod` an oscillator
(the glide and vibrato are the note's, and four full pmods a voice would cost four ticks).

Measured over 10 s at 30 cents, rate 3 Hz (`test_drift`): peak 30.00 of 30 cents, RMS 18.05, and the two
oscillators' walks correlated at r = −0.075 (with 4 oscillators, before the checkpoint: every pair |r| ≤ 0.155). The threshold is 0.35: the walks must be independent, not identical.

## Band-limited oscillators

Two methods were built behind an internal switch and measured against each other (plan 04-04 AC-3). The table won;
PolyBLEP was removed from core/ at the checkpoint (Carlos, 2026-12-19). Its numbers stay here.

**Table ("mip-map").** 9 octave-spaced tables of a band-limited saw in rodata. Table t holds the saw's first
K_t = ⌊(1 − 16 000/Fs)·2^(t+1)⌋ harmonics (1, 2, 5, 10, 20, 40, 81, 163, 326) and serves phase steps in
[2^−(t+2), 2^−(t+1)). The table comes from the step's float exponent, so the choice costs no search. Every harmonic
stays below Fs − 16 kHz at the top of its range, so any alias folds above 16 kHz. The lengths are 64 to 4 096 points,
read with linear interpolation. Pulse = saw(p) − saw(p + w).

**PolyBLEP (removed).** A naive saw with the 2-point polynomial correction at each wrap; pulse the same way, from two
saws.

**Rodata.** The tables are 13 257 floats, **53 028 B** (53 084 B with their offsets), against the app slot's
≈ 581 KB. On the FM-1 they are read from XIP flash, so cache misses are not in the cost model; the M0 calibration
checks them.

### Aliasing

`make alias-cloud` (`host/cloud_tone.c` renders the voice itself; `tools/alias/cloud_aliasing.py` analyses it and
fails if the threshold fails). The PolyBLEP rows are from the same script before the removal.
Blackman-Harris window over 65 536 samples. Bins within 6 of a harmonic are harmonic; the rest of 20 Hz–16 kHz is
alias.

The threshold was fixed in the plan before measuring: with the filter open, notes up to 96, saw and pulse 50 %, one
oscillator, **SAR ≥ 60 dB** and **every alias component ≥ 70 dB below the fundamental**.

| method | wave | worst SAR | worst alias | notes 24..96 failing |
|---|---|---|---|---|
| table | saw | 74.5 dB | −89.1 dB | 0 of 13 |
| table | pulse | 76.1 dB | −89.2 dB | 0 of 13 |
| PolyBLEP | saw | 43.8 dB | −47.8 dB | 9 of 13 (from note 48) |
| PolyBLEP | pulse | 46.6 dB | −47.8 dB | 9 of 13 (from note 48) |

Reported beyond the threshold:
- **Pulse 10 % and 90 %**, notes 60, 84, 96: table SAR ≥ 78.3 dB, alias ≤ −80.6 dB; PolyBLEP down to 37.3 dB.
- **Resonance peak** (cutoff 8.4 kHz, Q 20): table SAR ≥ 70.2 dB, worst alias −66.5 dB (saw, note 72: an alias near
  the peak is raised 26 dB by the filter); PolyBLEP down to 29.1 dB.
- **Table switches** (2 cents under and over each table's top): SAR ≥ 68.8 dB on both sides (table 1, 11 kHz: the
  saw there has 2 harmonics); level jump at most 0.04 dB.
- **A glide across 5 switches** (note 60 → 108 over 2 s): the largest change of a 2 048-sample RMS between hops of
  256 is 0.17 dB, the same as PolyBLEP's, which has no switches.

**The choice rule** (the cheapest method that passes): only the table passes, and it is also the cheaper (below).
The table method wins; Carlos confirmed it at the 04-04 checkpoint and PolyBLEP was removed. The table's figures are
the same after the removal.

## Filter

One TPT state-variable low-pass a voice (Zavalishin, "The Art of VA Filter Design" rev. 2.1.0, ch. 4; in Simper's
"SvfLinearTrapOptimised2" form). Coefficients are set once a tick:
- cutoff = cutoff + key·(note − 60) + fenv·(filter envelope), in semitones, clamped to **[20 Hz, 0.45 Fs]**;
- the prewarp g = tan(π fc / Fs) comes from `npiq_tan_pi` (core/util/dspmath.h: sin and cos by Taylor series, one
  division, no libm), **worst relative error 3.83e-6** over [0, 0.49];
- k = 1/Q, never 0: the filter does not self-oscillate.

Measured (`test_svf_response`, `test_svf_bounded`):
- the magnitude at 5 cutoffs × 3 resonances is within **0.00084 dB** of the analytic TPT response (tolerance
  0.01 dB, including the tan error);
- at Q 20 the peak gain is 20.00 (26.0 dB);
- 60 s of noise at Q 20 peaks at 8.6; 60 s of silence after it leaves the state at exact 0, none subnormal;
- 2 voices at Q 20 for 60 s peak at 12.86, then exact silence with no subnormal state (4 voices, before the
  checkpoint: 19.91).

State below 1e-20 is flushed to 0 once a tick (the KIT's rule), not per sample, because FTZ on the pi32v2 is
unverified.

## Envelopes and velocity

Amplitude and filter envelopes are the FM's: a formula on the 32-sample tick, so the output does not depend on how
the render is split. Attack 0 is full at the note's own sample. Release falls 60 dB in its time, then the voice is
floored to 0 and costs one check.

Velocity: `npiq_fm_vel[v]` (128 entries) is the gain at sensitivity 1. At sensitivity s a note takes its s-th
power: gain in dB = −(s/7) × 40 × (127 − vel)/126.

Glide is per voice: a voice glides from its own last note with pmod's glide time. There is no mono-legato mode.

## The pool

Up to 2 voices (`NPIQ_CLOUD_VOICES_MAX`; HANDOFF 5.1 asks 4): Carlos, the 04-04 checkpoint, provisional until the M0
calibration. The count in use is set at init.

A note-on takes, in order:
1. a voice already on the same note;
2. an idle voice;
3. the quietest voice in release (by amplitude envelope);
4. the voice with the oldest held note.

With release up to 10 s nearly every note-on steals, which is why a voice in release goes first. A retriggered or
stolen voice's old sound fades out over 32 samples while the new note starts.

## Render contract

See [CORE.md](CORE.md), "CLOUD voice". In short: adds n samples into `out`, at most `NPIQ_CLOUD_EV_MAX` = 12
events at their offsets, invalid ones counted (refused, stray, late, stolen), output identical at any block size,
gcc = clang.

## The patch in the pattern (plan 04-08)

The CLOUD TRACK's patch can live in the pattern (`npiq_cloud_sound`, docs/CORE.md "Sound per TRACK"): own 0 plays the
factory patch chosen with SEL + ALGORITHM, own 1 the pattern's own patch, edited on the SOUND screen (EDIT). The
engine applies a changed patch at a call's start, once. **An edit acts at each voice's next note**: a voice copies
the prepared patch when its note starts, so a sounding note keeps its sound to its end. A filter or level sweep on a
held note is not heard until the next note; making some settings act at once would change the voice's DSP and cost,
and is not in this plan.

## Cost and RAM

See [BUDGETS.md](BUDGETS.md), "The CLOUD voice (04-04)" and "The CLOUD in the render (04-06)".

`sizeof(npiq_cloud)` at V = 2, N = 2 is **1 148 B** on the target (a voice 372 B). With it and its routing in the
engine, `sizeof(npiq_engine)` is 19 976 B on the target (`NPIQ_RAM_ENGINE_MAX` 24 576).

## Tests and goldens

- `tests/test_cloud.c`: 532 876 checks; writes the cloud hash 981c5389, equal on gcc and clang.
- `host/cloud_demo.c`, `make demo-cloud`: chords per waveform, a spread sweep, DRIFT 0 vs 30, a filter sweep with
  resonance, slow attack and release, a glide, saws on C5, C6, C7.
- `tests/check_cloud_wav.py`: peaks and pitch probes (worst 0.004 cents).
- Golden `tests/golden/cloud_demo.sha256` (10 s), re-recorded once at the checkpoint (03313963…).
- `tests/mutate_cloud.py`: 20 of 20 mutants caught.
- In the engine (plan 04-06): `tests/test_engine_cloud.c` (events against the sequencer's reference, gate and
  handover, ownership, FM and CLOUD owners apart, live burst, stop, panic, patch, seed); golden
  `tests/golden/cloud_beat.sha256` (4ce52326…); `tests/mutate_engine_cloud.py`: 17 of 17 mutants caught.
