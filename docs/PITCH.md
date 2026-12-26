# PITCH — the pitch core (`core/pitch/`)

Plan 04-01. This is the part of PITCH deviation (HANDOFF §5.3) that every pitched engine shares:

- **TUNING**: what frequency a note has.
- **DRIFT, glide and vibrato**: how that frequency moves while the note sounds.

No engine plays any of this yet. FM (our own 4-operator engine) and CLOUD will call it. The KIT is not tuned by
TUNING: its instruments keep their own `tune` in cents.

All pitch is in **cents relative to A4 = 440 Hz**. The GRID for PITCH is 12-TET, so a note on the GRID has
`100 × (note − 69)` cents, and every DEVIATION adds cents to that.

## TUNING

A table holds 12 offsets, one per degree above the **reference note**. Each offset is the degree's deviation from
12-TET, stored as `int16` hundredths of a cent.

Degree 0, the reference note's own pitch class, is always 0. **The reference keeps its 12-TET pitch** and the
other eleven classes move around it. Example: the just table with reference A keeps A4 at 440 Hz and puts C#5
(a 5/4 above it) 13.69 cents below 12-TET.

```
cents(note) = 100 (note − 69) + off[(note − ref) mod 12] / 100 + extra
inc(cents)  = (440 × 544 / 24 000 000) × 2^(cents / 1200)        turns per sample, Fs = 24 000 000 / 544 Hz
```

- `extra` carries everything added per note: RICOCHET rise, glide, DRIFT and vibrato.
- `inc` is clamped to [1e-6, 0.45]. At the top that is 0.45 Fs, so a frequency never wraps. At the bottom it is
  0.044 Hz, so the increment is never a denormal.
- `npiq_exp2` is the 2^x used by the KIT. Against libm over every table, reference note, MIDI note and extra
  cents from −2 400 to +2 400, the worst error is **0.006 cent** (`tests/test_pitch.c`).

### Tables

| # | Name | How the offsets are made |
|---|------|--------------------------|
| 0 | 12-TET | all 0 (the GRID) |
| 1 | 5-limit just | 1, 16/15, 9/8, 6/5, 5/4, 4/3, 45/32, 3/2, 8/5, 5/3, 9/5, 15/8 |
| 2 | Pythagorean | degree 7k mod 12 = k fifths of 3/2, k = −3 (E♭) … 8 (G♯), octave-reduced; the wolf sits G♯–E♭ |
| 3 | quarter-comma meantone | the same chain with fifths of 5^(1/4) = 696.578 cents |
| 4–7 | authorial | **placeholders, equal to 12-TET**, until Carlos defines them (HANDOFF §12 #2) |
| 8–15 | user | in RAM (`npiq_tuning_bank`, 192 B). Initialised to 12-TET; each offset clamped to ±200.00 cents; degree 0 forced to 0 |

- The factory tables are `const`: 192 B of rodata on the target.
- core/ has no libm, so their values are literals. The test recomputes them from the ratios with libm, to within
  0.005 cent.
- Spot values are also written into the test by hand: just M3 −13.69, just fifth +1.96, Pythagorean M3 +7.82,
  meantone fifth −3.42, meantone M3 −13.69.
- An index outside 0–15 reads table 0.

**Writes are not for the audio path.** `npiq_tuning_set_user` and `npiq_tuning_bank_init` run on the UI side. The
render reads tunings only from data handed over at a block start (CORE.md, "Pattern handover"), never from a table
being written. The FM plan adds per-TRACK tuning fields to the pattern, so the pattern layout changes only once.

## MTS SysEx (plan 04-09)

`core/pitch/mts.{h,c}` parses MIDI Tuning Standard SysEx into the user tables. It runs on the UI side (in the app,
XIP, not `NPIQ_HOT`). The app feeds it whole frames, F0 and F7 stripped; the engine gets the result through its
tuning bank (below).

**Forms taken.** The device ID is not filtered.

| Form | Bytes | Target |
|------|-------|--------|
| scale/octave, 1 byte (`7E/7F id 08 08 ff gg hh ss×12`) | 19 | user1 (table 8) |
| scale/octave, 2 byte (`7E/7F id 08 09 ff gg hh (msb lsb)×12`) | 31 | user1 (table 8) |
| bulk dump (`7E id 08 01 tt name×16 (xx yy zz)×128 cs`) | 406 | program tt 0–7 → user1–8 (tables 8–15) |
| single note (`7F id 08 02 tt ll (kk xx yy zz)×ll`) | 6 + 4·ll | program tt 0–7 → tables 8–15 |
| single note, banked (`7E/7F id 08 07 bb tt ll …`) | 7 + 4·ll | bank 0 only; tt 0–7 → tables 8–15 |

The scale/octave channel mask (`ff gg hh`) is ignored: there is one tuning per table, not per channel.

**Values**, in hundredths of a cent, integer only, rounded half away from zero:

- 1 byte: `(ss − 64) × 100`, so −64 … +63 cents.
- 2 byte: `(v − 8192) × 10000 / 8192`, so −100.00 … +99.99 cents.
- A frequency word: `((xx − note) × 16384 + yyzz) × 10000 / 16384` from the note's own 12-TET pitch.
- `7F 7F 7F` means "no change": the table keeps that class.

`tests/test_mts.c` checks every fraction against a double oracle, to the hundredth.

**How a frame becomes a table.**

- A table holds one offset per pitch class, so a frame is reduced to 12 values. Single note: the entries in order,
  the last one of a class wins. Bulk: notes 60–71 (C4–B4). A bulk octave that differs from C4's by more than 1 cent
  is counted in `octave_mismatch`; the frame is still taken.
- C's value is then subtracted from every class, since degree 0 is 0 by definition. A message that only moves C moves
  every other class the other way, which is the same tuning relative to C.
- Each value goes through `npiq_tuning_set_user`, which clamps to ±200 cents (counted in `clamped`).
- Classes the frame leaves out keep their current value.
- A table is written at reference 0 (C). A PITCH block with reference r rotates it.

**Refusals.** `npiq_mts_parse` returns 1 for a frame with an MTS header and 0 for anything else (another sub-ID, a
dump request `08 00`, a bulk dump in real-time form, a single note in non-real-time form). With 1, `refused` says
why nothing was written: `LENGTH` (any length other than the form's), `BYTE` (a byte ≥ 0x80), `CHECKSUM` (bulk:
XOR of every byte before it, & 0x7F), `PROGRAM` (a program 8–127, or a bank other than 0). A refused frame writes
nothing.

Dumps, requests and persistence are phase 7.

## The engine's tuning bank (plan 04-09)

The engine holds two banks: `bank`, read by the render, and `bank_in`, written by the UI.

- `npiq_tuning_publish(e, b)` copies a whole bank into `bank_in` and raises `bank_req`. It returns −1, and writes
  nothing, while an earlier publish has not been taken (`npiq_tuning_pending`).
- At the start of a render call, `bank_take` copies `bank_in` into `bank` (48 words) when `bank_req` ≠ `bank_ack`,
  then writes `bank_ack`. It counts each copy in `bank_takes`.
- The FM and CLOUD pools point at `bank`. They read it at note-on, so a sounding note keeps its pitch and the next
  note uses the new table.
- Panic, stop and patch changes leave the bank alone. `npiq_init_instrument` resets it to 12-TET.
- The app keeps its own bank as the source of truth and publishes it whole, coalesced, from its main loop.

## Pitch modulation (`npiq_pmod`, one per voice)

| Setting | Range | Unit |
|---------|-------|------|
| DRIFT depth | 0–100 | cents; \|DRIFT\| never exceeds it |
| DRIFT rate | 0.05–10 | Hz (stored as hundredths), the walk's corner frequency |
| glide time | 0–10 000 | ms, for any interval (mono-legato) |
| vibrato depth | 0–100 | cents, peak |
| vibrato rate | 0.1–12 | Hz (stored as hundredths) |
| vibrato delay | 0–5 000 | ms from the note; then a 200 ms linear fade-in |

`npiq_pmod_cfg_clamp` clamps every setting and returns how many it changed. `npiq_pmod_set` clamps its own copy, so
an unclamped setting never reaches the walk.

### Control rate

- A tick runs every **32 samples** (1 378.7 Hz), counted on the voice's own counter, so the output is the same
  for any block size. This is tested bit for bit at block sizes 1, 7, 64, 128, 256, 1 000 and random sizes.
- At each tick the value for the **next** tick boundary is computed. Between boundaries:
  - `npiq_pmod_run` ramps linearly in cents.
  - `npiq_pmod_run_inc` ramps geometrically in frequency: the frequency curve of that same linear ramp in cents.
    It costs two `npiq_exp2` a tick and one multiply a sample.
  - `npiq_pmod_hold` (plan 04-02 Task 4) holds one value over a tick. It returns the increment at the tick's first
    sample, or at the note's after a note: the value `run_inc` gives there. It costs one `npiq_exp2` a tick and
    nothing a sample. The FM voice uses it, because the voice holds its operators' frequencies over a tick. A voice
    uses either `run_inc` or `hold`, never both on one `npiq_pmod`.
- At the fastest settings (vibrato 100 cents at 12 Hz, 10 ms glides), `run_inc` stays within **0.006 cent** of
  `npiq_pitch_inc` applied to every sample.

### DRIFT

White noise `u`, uniform in [−1, 1) with variance 1/3 (xorshift32, seeded per voice), goes through two cascaded
one-pole lowpasses at the corner R, once a tick:

```
y1 += k (s u − y1);   y2 += k (y1 − y2);   DRIFT = D × soft(y2)
k = 1 − e^(−w),  w = 2π R × 32 / Fs ≤ 0.0456        (series to w³; error < 2e-7)
```

- For unit input variance, the cascade's stationary variance is `k⁴ (1 + p²) / (1 − p²)³ = k (1 + p²) / (2 − k)³`,
  with p = 1 − k.
- `s = √(0.75 (2 − k)³ / (k (1 + p²)))` sets the RMS of y2 to 0.5.
- `soft(x) = 1.5x − 0.5x³` on [−1, 1] and ±1 outside, so **|DRIFT| ≤ D by construction**.
- Measured RMS is 0.58–0.60 D.
- **Why two poles.** A single pole has a Lorentzian spectrum, which leaves 1 − (2/π) atan 4 = **15.6 %** of its
  power above 4R. Two poles leave `1 − (2/π)(atan 4 + 4/17)` = **0.6 %**. Measured: 0.63–0.67 % at R = 0.05,
  0.3, 1 and 10 Hz, with Welch Hann segments on the decimated walk.
- Voices with different seeds are uncorrelated: r = −0.009 over 10 minutes at 1 Hz.
- The walk runs whether or not a note is playing. It never resets at a note, so the voice keeps its own slow
  wander, and it starts at 0, on the GRID.

### Glide and notes

- `npiq_pmod_note(m, target, legato)`:
  - **Without legato**, or when the glide time rounds to no tick, the pitch is the target from the next sample:
    the ramp restarts flat.
  - **With legato**, the pitch glides linearly in cents from where it is now:
    - The ramp holds the current value until the next tick, so the pitch never moves away from the new target.
    - The glide then lands on the tick boundary nearest the glide time, within 32 samples of it.
    - The landing value is assigned, not accumulated: it is the target bit for bit.
    - A new target in the middle of a glide starts from the current pitch and takes the same time again.
- Every note re-arms the vibrato.

### Vibrato

- The vibrato is 0 until the first tick boundary at or after its delay.
- Then it fades in linearly over 200 ms, using a phase accumulator and `npiq_sin_turn`.
- It is clamped to ±depth, because the sine approximation is within 0.001 of a true sine.
- Measured frequency is within 1 % of the rate from 0.1 to 12 Hz.

## PITCH per TRACK (plan 04-07)

Each pitched TRACK (FM, CLOUD) has a PITCH block in the pattern, `npiq_track_pitch` (`core/seq/pattern.h`, 16 B):
`own`, TUNING `table` (0–15) and `ref` (pitch class 0–11), `drift_depth`, `drift_rate`, `glide_ms`, `vib_depth`,
`vib_rate`, `vib_delay_ms`, and `spread` (the CLOUD's unison, cents 0–100; ignored on the FM). Ranges are this file's
(04-01). The UI writes it through `npiq_pattern_pitch_set`, which clamps every field: the render never clamps it.

- **own = 0** (the default; a zeroed pattern): the TRACK plays its patch's own TUNING, pitch modulation and spread.
  The block's other fields mean nothing. Every golden made before 04-07 is this case, and is unchanged.
- **own = 1**: the block's settings replace the patch's, now and over every later patch, until own goes back to 0.
  The patch's DRIFT seed is kept.
- **When it acts.** The engine keeps the block it last applied for each TRACK (`pitch_in`) and compares it with the
  live pattern's at each call's start: a fixed compare, no pass over the pattern. Only a difference applies it, at
  most once a TRACK a call (`pitch_applies` counts them). With a patch change in the same call, one apply serves both:
  the patch is set and the block read over it.
- **What a sounding note does.** The TUNING (table, reference) and the spread act from each voice's next note. DRIFT,
  glide and vibrato settings act at once (`npiq_pmod_set`), as a patch change's do.
- **The KIT's and TAPE's blocks** are never read: any value in them changes no sample (test).
- **The PITCH DEVIATION** (plan 07-01): `cents`, ±50, PRESETS' value, from the SCENES (docs/SEQ.md "SCENES"). It
  shifts every note of FM and CLOUD by that many cents, whatever `own` is. `npiq_pattern_pitch_set` and
  `npiq_pattern_cents_set` clamp it (the latter refuses KIT and TAPE).
  - **A new note** carries it: the engine adds the TRACK's cents to the note-on's event (`route_put`), on top of a
    RICOCHET rise.
  - **A sounding note** follows at the next control tick. `npiq_pmod_set` moves the voice's base and glide target by
    the change (`npiq_pmod.off` keeps the offset it carries), so the tick itself is unchanged and the FM pool stays
    at its waiver.
  - The offset is added after the MIDI 0..127 clamp of the rise, so a note can reach MIDI 127 + 50 cents.
  - 0 (every golden before 07-01) leaves every sample unchanged.

### RICOCHET rise

A RICOCHET step's bounce k sounds k × rise cents from the step's note (the sequencer's `e->cents`, rise ±1 200 a
bounce, count ≤ 16: at most ±19 200). It travels in `npiq_vev.cents` (the event stays 8 B) and is added to the note's
TUNING pitch. The sum is held within MIDI notes 0..127 in 12-TET (−6 900 to +5 800 cents from A4), the range every pitch
test and the aliasing audits cover; a pitch inside it is unchanged, a rise past it holds at the edge. A live note
has rise 0. On a mono-legato patch a bounce under its hit's gate is a legato note and glides, as a step would. When a
mono note is released back to a held one, that note sounds at its TUNING pitch (a bounce's rise is not remembered).

### Pitch words (for the PITCH screen)

At each call's end the render writes, per pitched TRACK and voice (`pitch_word[2][2]`, `pitch_drift[2][2]` in
`npiq_engine`):

- `pitch_word`: the note (bits 0–6), sounding (bit 7), and the whole DEVIATION from 12-TET in tenths of a cent
  (bits 16–31, int16, held at ±3 276.7): TUNING offset + DRIFT + glide + vibrato + rise. It is the pitch the voice's
  next sample takes (`npiq_vpitch_now`: the held value inside a tick, the next tick's at a boundary) minus the
  note's 12-TET pitch. On the CLOUD it adds the oscillators' mean DRIFT; the spread (symmetric about 0) and the
  patch's tune (the sound's) do not count.
- `pitch_drift`: DRIFT alone, tenths of a cent. FM: the voice's walk at its next tick boundary (at most 32 samples
  ahead). CLOUD: its oscillators' mean DRIFT.

Each is one aligned word, the render the only writer: a reader never sees half of one. The two words of a voice may
be one call apart, so one frame at most. The screen's band 4 (glide + vibrato + rise) is the whole DEVIATION minus
the TUNING offset minus DRIFT, worked out by the UI. `tests/test_pitch_track.c` checks the words against the voices'
own increments to 0.1 cent at call ends.

## Cost and RAM

| What | Value | Where |
|------|-------|-------|
| one voice's `npiq_pmod_run_inc`, a 256-frame block, DRIFT + glide + vibrato on | 18.0 cycles/frame (36.0 at × 2) | `make cost` (model), 16 % of the FM line |
| `npiq_pmod` | 100 B a voice | host and target |
| user tunings (`npiq_tuning_bank`) | 192 B | RAM; the engine holds two (`bank`, `bank_in`) |
| `bank_take`, the compare (and the 48-word copy when a bank is published) | 118 cycles a call at most | `make cost` (model) |
| factory tunings | 192 B | rodata |

- A pitched voice pays this cost on top of its oscillators.
- The FM and CLOUD voice counts come from these numbers (Carlos, 2026-12-13); no budget line was moved.
- `npiq_pmod_set` costs roughly 6 divides plus the square root. Call it when settings change, at a block start,
  not every block.
