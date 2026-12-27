# core/ — contract and rules

`core/` is npiq FW-1's sound engine: sequencer, voices and effects, in pure C99. It builds unchanged
for the host (tests, WAV renders), and for the FM-1 (JieLi clang 4.0.1, through fm1-base). It knows
nothing about the platform. The platform calls it.

## Render contract

```c
#include "core/npiq.h"

static npiq_engine eng;                 /* static memory: core/ never allocates */
npiq_init_instrument(&eng, seed, bpm100, &pattern);   /* or npiq_init(&eng, seed): the test probe */
npiq_render(&eng, lr, n, master_q12);   /* from fm1-base's app_render, in the audio interrupt */
```

Two modes. **Instrument** (`npiq_init_instrument`, plan 03-03): the sequencer plays the pattern and the KIT sounds
it. **Probe** (`npiq_init`): the 02-01 test signal, kept for the core golden. Init runs before the render can (never
under it: it zeroes the engine).

| Item | Value |
|---|---|
| Frames | `n` stereo frames, interleaved L, R; any `n` ≥ 0 (`n = 0` writes nothing) |
| Sample format | `int32_t`, 24-bit full scale: −8 388 607 … +8 388 607 (fm1-base `app_render`) |
| Sample rate | 24 MHz / 544 = 44 117.647 Hz (`NPIQ_FS_NUM / NPIQ_FS_DEN`); WAV headers say 44 118 |
| Block size | the platform's is 256 frames (≈ 5.8 ms). The output never depends on how a render is split into calls (AC-03) |
| `master_q12` | 0 … 4096, 4096 = unity; higher values count as 4096. Read once per call, so the gain is constant within a call, as in fm1-base's template |
| Seed | same seed → same output, bit for bit, on the same binary (AC-02) |

Internally everything is float, full scale ±1.0. The output stage (`core/mix/out.c`) maps NaN to 0
and clamps in float before converting, since a float → int conversion out of range is undefined in C.
It rounds half away from zero and clamps again as an integer.

## Instrument mode: one render call

1. **Handover** (once a call): a published pattern becomes the live one (below). Then a published tuning bank
   becomes the render's (`bank_take`, plan 04-09: docs/PITCH.md, "The engine's tuning bank"). Then the live pattern's
   SIGNAL blocks are compared with the engine's copy (`signal_take`, plan 05-01): a changed block starts a 64-sample
   gain ramp on its TRACK (docs/MIX.md).
2. **Transport** (once a call): `play_req` is a level. Start: every TRACK at step 0, loop 0, the KIT's noise
   reseeded (a start sounds the same every time). Stop: nothing more is emitted; queued hits and RICOCHET balls
   are dropped, sounding voices ring out; playheads `NPIQ_PLAYHEAD_NONE`.
3. **Panic** (once a call): every KIT, FM and CLOUD sound fades out over 32 samples (`npiq_panic`, below); notes queued
   before it are dropped.
   **FM and CLOUD patches** (once a call): a factory patch asked for with `npiq_fm_patch_select` or
   `npiq_cloud_patch_select` is handed to its pool ("FM TRACK", "CLOUD TRACK", below).
4. **Live notes** (once a call, below): up to 8 are taken; each KIT note becomes a hit at offset 0 of the first
   chunk, put before the sequencer's events.
5. **Chunks** of at most 256 frames (`NPIQ_ENGINE_CHUNK`): the sequencer's events for the chunk; the KIT's
   events sorted by voice (a stable counting sort: same-sample ties keep the sequencer's order); then each voice in
   instrument order renders up to each of its own hits, is hit, goes on (the open hat also stops where a closed hat
   chokes it); the output stage puts the chunk out and zeroes the mix. Voice by voice in instrument order, each
   frame gets its voices added in the same order as one frame at a time, so the sound is the same bit for bit.
   Then the FM TRACK's events for the chunk go to one `npiq_fm_render` call, whose mono sound is added into both
   channels ("FM TRACK", below), and then the CLOUD TRACK's to one `npiq_cloud_render` call, added the same way
   ("CLOUD TRACK", below).
   **Mix and limiter** (plan 05-01, docs/MIX.md): the KIT's chunk is levelled and panned in place, the FM and CLOUD
   pools' mono outputs are levelled, panned and added, and the send buses are filled while a send is on. The echo's
   and the reverb's returns are added next (plan 05-03, docs/FX.md; skipped with one compare while off). The bus then
   goes through WEAR (plan 05-02, docs/WEAR.md; skipped with one compare while off), the master limiter, then MASTER
   and the output stage: mix → returns → WEAR → limiter → MASTER.
   The result is the same, bit for bit, in every block size (`tests/test_engine.c`, `tests/test_engine_fm.c`,
   `tests/test_engine_cloud.c`).

**Event bound.** At most 2 steps a TRACK fall in a chunk (the shortest step, 1/32 at 300 BPM, is 1 103 samples:
static assert), so 2 × (8 KIT instruments + 3 other TRACKS) + 11 voices × 3 bounces + 8 live notes = **63**
(`NPIQ_ENGINE_EV_MAX`), of which **48** on the KIT (`NPIQ_ENGINE_KIT_EV_MAX`) and **6** on one voice
(`NPIQ_ENGINE_VOICE_EV_MAX`: 2 steps, 3 bounces, 1 live note). The worst-case pattern (300 BPM,
1/32, every instrument, RICOCHET on every step, JITTER 100 %) drops nothing; the most seen in a chunk is 11.

**Words the UI reads** (each written by the render only, one aligned word): `ack`, `live`, `playing`,
`playhead[4]`, `events`, `kit_hits`, `inst_hits[8]` (03-06: the same per instrument), `kit_dev`, `inst_dev[8]` (the sequencer's events only), `live_hits`,
`note_tail`, `stamp_head`, `stamp_lost`, `bank_ack`, `bank_takes` (04-09), and `rico_k[11]` (03-07: one byte a voice, the last sound's bounce number,
0 for its hit, `NPIQ_RICO_K_NONE` since init or the transport's start; a live KIT note sets 0, since it cuts the
ball). The array has a 12th byte in what was padding, so the masked index can never write outside it.

## Live notes (plan 03-05)

The keys in KEYS mode play the focus TRACK through two single-producer, single-consumer rings of 16
(`NPIQ_NOTE_QUEUE`) in `npiq_engine`:

| Ring | Writer of the entries and of `head` | Writer of `tail` |
|---|---|---|
| notes `note_q` | the UI (`npiq_note_push`; full: -1, `note_full`++) | the render (`take_notes`) |
| stamps `stamp_q` | the render (`take_notes`; full: `stamp_lost`++) | the UI (`npiq_note_taken`) |

Indices wrap freely; an entry is written before the index that publishes it, and read before the index that hands
it back (`NPIQ_BARRIER`), as in the pattern handover. The render never trusts the UI's words: the TRACK and the
instrument are masked, the velocity clamped to 1..127, and the take stops after 16 entries whatever the indices say.

**The take rule.** At a call's start, after the pattern, the transport and a panic: notes in push order, at most 8
(`NPIQ_NOTE_PER_CALL`), at most one a KIT voice. The first note that must wait (its voice already took one) stops
the take: the notes after it wait too, so take order is push order. A KIT note is a hit at offset 0 of the first
chunk, written into `ev[]` before the sequencer's events. The counting sort is stable, so a live hit comes before
a step's hit on the same voice at sample 0. It plays exactly as a step's hit would at that sample: the closed hat
chokes the open hat, and the hit ends the voice's RICOCHET ball, as a step's hit does. A KIT note of velocity 0
plays at 1. An FM note (TRACK 1) is a note-on at offset 0 of the first chunk, or with velocity 0 a key-up; at most
`NPIQ_ENGINE_FM_LIVE_MAX` = 3 a call, the next one waits ("FM TRACK"). A CLOUD note (TRACK 2) likewise, on the
CLOUD pool, at most `NPIQ_ENGINE_CLOUD_LIVE_MAX` = 3 a call ("CLOUD TRACK"). TRACK 3 notes are taken and stamped, with
no sound of their own here: a TRACK 3 note-on also writes the TAPE's key word in `npiq_note_push` (plan 06-02), and
the TAPE plays its slice at the next call's start (docs/TAPE.md "Slices"). A key-up gets no stamp. Take order is push order: a note that must wait holds every note
pushed after it, whatever its TRACK, until the next call (a burst of 8 FM + 8 CLOUD notes is taken in at most 6
calls, none lost, each TRACK in order: `tests/test_engine_cloud.c`).

**The stamp** says where the note fell, for real-time recording: the TRACK, the instrument or note, `playing`,
and from `npiq_seq_where`:
- the nearest step's position, with a tie going to the later step;
- `dev` = the call start's sample − that step's grid, + late;
- the length and divisor as played;
- half a step in samples at the take's tempo.

`npiq_seq_where` is pure integer:
- its grids are `next_grid − k × tps`;
- the distance ahead comes from `npiq_clock_samples_ahead` and the distance behind from
  `npiq_clock_samples_since`, both exact up to a whole step at 1/4 (384 ticks);
- `DEN / inc` and `DEN % inc` split the product, so nothing overflows 32 bits;
- a past grid is measured at the current tempo.

`tests/test_seq.c` checks 48 000 stamps against a tick oracle: 6 divisions, 20–300 BPM, random lengths and call
sizes, all within ±half a step. A note that lands on a grid has dev 0. A note in the call that starts the
transport is step 0, dev 0; a note in the call that stops it is `playing` 0.

**What is heard is what is stamped.** The note sounds at the call's first sample, the same sample the stamp
measures. The input is therefore quantized to the call (5.8 ms at 256 frames) and to the UI's frame, which reads
the keys: the latency is at most one frame plus one block. The stamp records the sound as heard, not the finger.

**Cost** (docs/BUDGETS.md): 8 live hits a block cost about 9.5 cycles a frame each at × 2; the KIT line took 63
from the reserve (Carlos, 2026-12-13).

## Pattern handover (RT-01)

Two `npiq_pattern` buffers. The render reads `pat[live]` only; the UI writes only the other one. No lock, no copy
on the audio path.

| UI state | `npiq_edit_begin` | Leaves by |
|---|---|---|
| EDITABLE | the writable pattern | `npiq_edit_publish`: `published++` → PENDING |
| PENDING (published, not taken) | NULL | the render takes it → STALE |
| STALE (`ack == published`) | NULL | `npiq_edit_sync`: copies the now-live pattern into the writable one → EDITABLE |

The render, at a call's start: if `published != ack`, it flips `live`, points the sequencer and the KIT at the new
pattern, then writes `ack`. `npiq_edit_view` gives the UI the newest pattern in any state (it re-reads `ack` until
it is steady, since the swap can land between its reads). The app keeps the controls' turns that arrive while a
publish is pending and applies them at the next `npiq_edit_begin`, so no detent is lost.

**Why this is enough on the FM-1.** One core; the render runs in the audio interrupt, the UI in the main loop, so
the render runs to completion between two UI instructions and never the other way round. Every shared word is
`volatile`, a single aligned 32-bit access, and has one writer. `NPIQ_BARRIER()` (a compiler memory barrier)
keeps the pattern's stores before `published++`, and the swap before `ack`. No CPU barrier is needed on one core.

**What a swap changes.** Hits already queued keep their time, velocity and flags. A RICOCHET ball's shape is read
when it is thrown; the KIT's settings at each hit; a sounding voice keeps its own. A shorter length wraps a
playhead past the end to 0; a new divisor applies from the next step; DRAG is held to ±half a step.

## Panic

The platform calls `app_panic` from the main loop while the render may still run (fm1-base stops the audio
after it). `npiq_panic` lowers the transport and asks the render for silence; the render, at its next call, fades
every KIT, FM and CLOUD sound over 32 samples (as the hat's choke); since plan 06-01 it also disarms the TAPE (a
first pass in progress is cut and kept; the tape survives). Nothing else changes. Re-initialising there instead would
let the interrupt render a half-zeroed engine (RT review, 03-03).

## Pitch (plan 04-01)

`core/pitch/`: TUNING tables, note → cents → turns per sample, and a per-voice pitch modulation (DRIFT, glide,
vibrato) at a 32-sample control tick. Not called by the engine yet; contract, formulas and numbers in
[PITCH.md](PITCH.md). Its sample counter saturates (rule 7) and its tick position is the counter mod 32, so nothing
wraps.

## FM voice (plan 04-02)

`core/voice/fm.{h,c}`: the FM TRACK's 4-operator voice and its pool (poly or mono-legato, up to 6 voices). The
engine plays it since 04-03 ("FM TRACK", below); settings, graphs and numbers are in [FM.md](FM.md).

Audio-path calls:
- `npiq_fm_render`, with its events;
- `npiq_fm_set_patch`;
- `npiq_fm_all_off`.

`npiq_fm_init` and `npiq_fm_patch_clamp` are set-up and UI side.

The render contract:
- **Adds** n samples (any n, 0 included) into a mono float buffer and never overwrites it.
- Applies at most `NPIQ_FM_EV_MAX` = 12 note events at their sample offsets. Counts, never drops silently: late,
  refused, stray and dropped.
- Output is bit-identical at any block size.
- `out` must not point into the pool. The operators write through `restrict` pointers into the pool's scratch and
  into `out` (04-02 EVIDENCE, RT-03).

The default patch is `npiq_fm_patch_init`: every operator silent, the band cap on. 04-03's factory patches are in
`core/voice/fm_patches.c`.

Two rules from the RT review (04-02 EVIDENCE, RT-01 and RT-02) bind the engine plan:
- **`npiq_fm_set_patch` runs in the render context only, between renders**, like the events. It rewrites the
  pool's prepared patch, which a note reads. The UI edits its own copy and hands it over, as with the KIT's
  patterns ("Pattern handover").
- **The engine bounds how often it runs.** `npiq_fm_set_patch` costs `npiq_fm_prepare`, a few thousand cycles;
  allow at most one a block, counted in the engine's cost.

## FM TRACK (plan 04-03)

TRACK 1 plays the FM pool (`NPIQ_ENGINE_FM_VOICES` = 2 voices, provisional until the M0 calibration).

**Patch.** `npiq_fm_patch_select(e, i)` asks for factory patch i (`core/voice/fm_patches.h`: OFF, BASS, BELL,
LEAD, KEYS). The render takes it at a call's start, at most once a call, so `npiq_fm_set_patch` runs at most once
a block (RT-01, RT-02 of 04-02). An unknown index is ignored. Patch 0 (OFF) is `npiq_fm_patch_init`'s, every
operator silent: a pattern whose TRACK 1 steps are on sounds nothing until a patch is chosen, so the demo beat's
KIT golden is unchanged. Sounding notes go on across a patch change; a change of play mode (poly and mono) stops
every voice, and the engine forgets its owners and gates with them. The patch is engine state, not pattern state.

**Gate.** A step's note lasts one step from its own sample (DRAG, JITTER and RICOCHET included):
`npiq_seq_gate` = 2 × ⌈half a step in samples⌉, at the tempo when the note starts. Never shorter than the grid
gap, so back-to-back steps overlap by a sample or two and a mono patch glides. At one sample a note-on comes before
a gate off. A step on a note that is still held restarts its gate.

**Ownership.** The sequencer holds a note while its gate is pending; a 128-bit mask (`live_own`) says which notes
a key holds. A key-up releases a note only if a key holds it. A key-down takes a note over from the sequencer (its
pending gate goes), so a gate off always releases a note the sequencer still holds. A step on a note a key holds
retriggers it, and it stays the key's (no gate).

**Pending gates.** A table of `NPIQ_ENGINE_FM_PENDING` = 4. Three suffice: a gate lasts ⌈a step⌉ + 1 sample and
at most 2 steps start in a chunk, each with at most 3 bounces sharing its note. If the table is full anyway the
newest note is released at once and counted in `fm_offs_forced`.

**Event bound.** Per chunk: 2 steps + 3 bounces + 4 gate offs + 3 live notes = 12 = `NPIQ_FM_EV_MAX`, so nothing
carries to the next chunk. That is why live FM notes are capped at 3 a call (the 4th waits, as the take rule
says). Past 12 (only after a tempo jump) an event is counted in `fm_dropped`.

**Transport and panic.** Stop: the sequencer's FM notes get their gate offs at the next chunk's sample 0 (released,
with their release tail); live notes sound on until their key-up. Panic: `npiq_fm_all_off` (32-sample fade), the
keys' mask and the gates cleared.

**Cost and RAM code.** Out of line, one loop a function, so `make cost` estimates each part (docs/BUDGETS.md, "FM
in the render"). On the FM-1 the pool, the pitch path and their set-up are RAM code; the engine's set-up reaches
`npiq_fm_init` through `NPIQ_FAR` (core/util/hot.h).

**Words the UI reads:** `fm_patch` (the patch in use), `fm_r.notes`, `fm_r.offs_forced`, `fm_r.dropped` (the
routing's counters, plan 04-06), and the pool's `refused`, `stray`, `late`, `dropped`.

**Golden.** `tests/golden/fm_beat.sha256`: `npiq_render --instrument --fm-patch 4` (the demo beat with KEYS), equal
at blocks 1, 7, 64, 128, 1000 and random; gcc and clang agree.

## CLOUD voice (plan 04-04)

`core/voice/cloud.{h,c}`: the CLOUD TRACK's unison voice and its pool (up to 2 voices, the 04-04 checkpoint). The
engine plays it since 04-06 ("CLOUD TRACK", below); settings and numbers are in [CLOUD.md](CLOUD.md).

Audio-path calls: `npiq_cloud_render` with its events, `npiq_cloud_set_patch`, `npiq_cloud_all_off`.
`npiq_cloud_init`, `npiq_cloud_patch_init` and
`npiq_cloud_patch_clamp` are set-up and UI side.

The render contract (the FM's):
- **Adds** n samples (any n, 0 included) into a mono float buffer and never overwrites it.
- Applies at most `NPIQ_CLOUD_EV_MAX` = 12 note events at their sample offsets. Counts, never drops silently:
  refused, stray, late, stolen.
- Output is bit-identical at any block size, and gcc = clang.
- `out` must not point into the pool (`restrict`, as the FM's RT-03).

From the RT review (04-04 EVIDENCE), the FM's two rules hold for the CLOUD:
- **`npiq_cloud_set_patch` runs in the render context only, between renders**, like the
  events (RT-01).
- **The engine bounds how often `npiq_cloud_set_patch` runs**: it costs `npiq_cloud_prepare`; at most one a block
  (RT-02).

## Note routing (plan 04-06)

The FM and the CLOUD TRACK are routed by one piece of code (`route_*` in `core/engine.c`), each with its own
`npiq_route` (`fm_r`, `cloud_r`): the chunk's events, the call's live notes, the pending gate offs, the keys' mask and
the counters (`notes`, `offs_forced`, `dropped`). Both pools take the same event, `npiq_vev` (`core/voice/vev.h`;
`npiq_fm_event` and `npiq_cloud_event` are that type) and at most the same number a call (static assert). Everything
the "FM TRACK" section says about the gate, ownership, the pending table, the event bound, stop and panic is the
routing's, and so holds for the CLOUD the same way. The two TRACKS' owners are separate: a note held on one is
never touched by the other's gates or key-ups (`tests/test_engine_cloud.c`).

## CLOUD TRACK (plan 04-06)

TRACK 2 plays the CLOUD pool (`NPIQ_ENGINE_CLOUD_VOICES` = V = 2, N = 2 oscillators; provisional until the M0
calibration, the 04-04 checkpoint).

**Patch.** `npiq_cloud_patch_select(e, i)` asks for factory patch i (`core/voice/cloud_patches.h`: OFF, WARM, GLASS,
DARK, BREATH). The render takes it at a call's start, at most once a call and only when it changed, so
`npiq_cloud_set_patch` runs at most once a block (RT-02 of 04-04). An unknown index is ignored. Patch 0 (OFF) is
silent (level 0): a pattern whose TRACK 2 steps are on sounds exactly as with them off until a patch is chosen (test),
so every golden made before 04-06 is unchanged. Voices take a new patch at their next note: a change never cuts a
sounding note. The patch is engine state, not pattern state.

**Gate, ownership, pending gates, event bound.** As the FM's ("Note routing"): one step from the note's own sample,
a note-on before a gate off at one sample, a RICOCHET bounce retriggers the step's note at its sample with its
velocity and its rise (plan 04-07), 2 steps + 3 bounces + 4 gate offs + 3 live notes =
`NPIQ_CLOUD_EV_MAX` = 12 a chunk (static assert from the engine's constants).

**Transport and panic.** As the FM's: a stop gives the sequencer's CLOUD notes their gate offs at the next chunk's
sample 0 (they ring out with their release); live notes sound on until their key-up. Panic: `npiq_cloud_all_off`
(32-sample fade), the keys' mask and the gates cleared.

**Seed.** The pool is seeded once, at `npiq_init_instrument`, from the engine's seed. A transport start does not
reseed it (as the FM's, unlike the KIT's noise): its phases and DRIFT walks run on across a stop and a start, so the
CLOUD's drift is continuous. A fixed seed and the same play / stop script give the same output bit for bit (test).

**Cost and RAM code.** Out of line, one loop a function; the CLOUD's own calls (`pools_begin`, `pools_chunk`,
`pools_live`) are counted as the CLOUD's code, so the KIT + SEQ figure carries none of it (docs/BUDGETS.md, "The CLOUD
in the render"). The engine's set-up reaches `npiq_cloud_init` through `NPIQ_FAR`.

**Words the UI reads:** `cloud_patch` (the patch in use), `cloud_r.notes`, `cloud_r.offs_forced`,
`cloud_r.dropped`, and the pool's `refused`, `stray`, `late`, `stolen`.

**Golden.** `tests/golden/cloud_beat.sha256`: `npiq_render --instrument --fm-patch 4 --cloud-patch 1` (the demo beat
with KEYS on the FM and WARM on the CLOUD), equal at blocks 1, 7, 64, 128, 256, 1000 and random; gcc and clang
agree.

## PITCH per TRACK (plan 04-07)

The pattern's `npiq_track_pitch` block of the FM and CLOUD TRACKS (docs/PITCH.md, "PITCH per TRACK") reaches the
pools at a call's start, in `fm_begin` / `cloud_begin`, after the transport and a panic:

- `pitch_take` compares the live pattern's block with `pitch_in[t]`, the one last applied (16 B, render-owned; the
  pools point at it). Equal: nothing. Different: it is copied field by field (no memcpy) and `pitch_applies` counts
  it.
- A patch change in the same call sets the patch, which reads the block over it (one apply). Otherwise a changed
  block calls `npiq_fm_set_pitch` / `npiq_cloud_set_pitch` (the CLOUD's through `NPIQ_CLOUD_FAR`: its pool runs from
  XIP until the M0).
- So `npiq_pmod_set` runs at most once a voice a call for a TRACK, however the UI edits (RT-02's rule).

The RICOCHET rise rides in `npiq_vev.cents`: `route_seq_note` copies the sequencer's `e->cents`; a live note and every
gate off carry 0. At each call's end `pools_words` writes the PITCH screen's words (`pitch_word`, `pitch_drift`).
Golden: `tests/golden/pitch_beat.sha256`, `npiq_render --instrument --pitch-demo --fm-patch 4 --cloud-patch 1` (the
demo beat with FM in just intonation + DRIFT + a rising RICOCHET step, CLOUD 12-TET + spread 30 + DRIFT), equal at
blocks 1, 7, 64, 128, 256, 1000 and random; gcc and clang agree.

## Sound per TRACK (plan 04-08)

The pattern holds one sound block each for the FM and the CLOUD (`npiq_fm_sound`, 76 B; `npiq_cloud_sound`, 52 B;
`core/seq/pattern.h`): `own`, `factory` and a whole patch. The patch structs live in `core/voice/fm_patch.h` and
`core/voice/cloud_patch.h` so the pattern can hold them (`fm.h` and `cloud.h` include them).

- **own 0** plays the factory patch chosen by the engine's request (`npiq_fm_patch_select`, as before 04-08).
  `factory` records which one, so a stored pattern says it; the app writes both together. Loading a project sets the
  request from the block (phase 7).
- **own 1** plays the block's patch. It wins over a factory request: the request is remembered (`fm_patch`,
  `cloud_patch`) and plays when the block goes back to own 0.

At a call's start `fm_begin` / `cloud_begin` run `sound_take` beside `pitch_take`:

- **Compare.** It compares the live pattern's block with the engine's copy (`fm_sound_in`, `cloud_sound_in`), every
  word, with no early exit, through a `may_alias` word type. When they differ it copies the block (volatile stores,
  no memcpy) and counts it in `sound_applies`.
- **Apply.** The patch in force is the copy's patch with own 1, else the chosen factory patch (`fm_cur`,
  `cloud_cur`). A new patch in force, or an edit of the own patch, is one `set_patch`, which also re-applies the PITCH
  block over it. Otherwise a PITCH change alone is one `set_pitch`. Either way it is at most one apply a TRACK a call.
- **The pool's pointer.** The pool points at the engine's copy, never at a pattern the UI may edit.
- **FM play mode.** A play-mode change stops the FM voices and forgets the routes, as a factory change does.

**An edit acts at each voice's next note.** The voices copy the prepared patch at note-on (`op_note`,
`cl_voice_note`), so a sounding note keeps its sound to its end. Only the pitch modulation settings act at once (the
patch's own, under a PITCH block with own 0).

The render is safe with any bytes in a block. Every field the voices index, count or divide by is bounded in
`npiq_fm_prepare` / `npiq_cloud_prepare`, `npiq_tuning_get`, `npiq_pitch_cents` and `npiq_pmod_set`.
`tests/test_sound_track.c` writes 10 000 seeded random blocks into the live pattern under `make sanitize`. The UI
side clamps with `npiq_pattern_fm_sound_set` / `npiq_pattern_cloud_sound_set`.

**Goldens.**

- `tests/golden/sound_beat.sha256` is `npiq_render --instrument --sound-demo`: an edited KEYS and an edited WARM in
  the pattern, and a second edit handed over at `NPIQ_SOUND_DEMO_SWITCH` frames, between notes. It is equal at
  blocks 1, 7, 64, 128, 256, 1000 and random, and gcc and clang agree.
- `--own-copy` (own 1 holding byte copies of the factory patches, no factory request) renders fm_beat and
  cloud_beat bit for bit.

## Tuning bank (plan 04-09)

`npiq_tuning_publish` / `bank_take` hand a whole `npiq_tuning_bank` from the UI to the render. They use the same
request/acknowledgement pattern as the pattern handover: `bank_req` written only by the UI, `bank_ack` and
`bank_takes` only by the render, each one aligned word, a compiler barrier on each side of the copy. The render never
reads `bank_in` unless a request is pending, and the UI never writes it while one is. The MTS parser
(`core/pitch/mts.c`) is UI-side and writes only the bank it is given. Details in docs/PITCH.md.

## Mix bus and limiter (plan 05-01)

Each TRACK's SIGNAL block (level, pan, echo and reverb sends, PUMP reserved) lives at the end of the pattern. It is
taken at a call's start and ramped over 64 samples. The dry bus goes through a −1 dBFS stereo-linked peak limiter
before MASTER. Law, buses, limiter and numbers: docs/MIX.md. `tests/test_mix.c`, `tests/mutate_mix.py`; golden
`tests/golden/mix_beat.sha256` (`host/render --instrument --mix-demo`).

## WEAR (plan 05-02)

The master block (WEAR's macro and six stage overrides, 8 B) lives at the end of the pattern. It is taken at a call's
start (`wear_take`, compared a word at a time like the SIGNAL blocks) and acts at the next 32-frame tick of WEAR's own
frame count. The chain runs on the dry bus between the mix and the limiter, inside `bus_chunk`: saturation, rate,
bits, wow/flutter, noise/crackle, compressor. While off, it is one compare and the bus is untouched. Init clears it;
a panic, a stop, a pattern or patch change keeps it. Chain, stretches, ranges, control and numbers: docs/WEAR.md.
`tests/test_wear.c`, `tests/mutate_wear.py`; golden `tests/golden/wear_beat.sha256` (`host/render --instrument
--wear-demo`).

## FX: the echo and the reverb (plan 05-03)

The FX block (8 B: echo time, sync, feedback, tone, return; reverb decay, damp, return) lives after the master block,
at the end of the pattern (2 784 B). It is taken at a call's start (`fx_take`, compared a word at a time) and acts at
the next 32-frame tick of the FX's own frame count. Both effects run at Fs/2 through polyphase IIR half-band
converters, on int16 lines the caller attaches once at init (`npiq_engine_fx_attach`: core/ keeps no writable global
and the engine has no room for them). The returns are added in `bus_chunk` between the mix and WEAR. A zeroed block
never runs either effect, whatever the sends; an effect runs while its return is up or its line still rings. A panic
fades the returns and clears the lines 64 B a tick; a stop or a pattern change keeps the tails. Block, loop, FDN,
converters, run rule and numbers: docs/FX.md. `tests/test_echo.c`, `tests/test_reverb.c`, `tests/mutate_fx.py`; golden
`tests/golden/fx_beat.sha256` (`host/render --instrument --fx-demo`).

## PUMP (plan 05-04)

The PUMP block (8 B: key, depth, attack, hold, release) lives after the FX block, at the end of the pattern
(2 792 B); each TRACK's amount is its SIGNAL block's `pump` byte. It is taken at a call's start (`pump_take`, after
`signal_take`, compared a word at a time; the amounts ramp over 64 samples). In `bus_chunk`, `npiq_pump_begin` puts the
chunk's key events in a 256-bit mask on the stack, each TRACK except the key's own is ducked just before its mix call
(its sends ducked with it), `npiq_pump_end` commits the envelope, then the FX returns (never ducked), WEAR and the
limiter. A zeroed block is depth 0: nothing is ducked. A manual hit (`npiq_engine_pump_hit`) keys at the next chunk;
a panic gives the envelope a 32-sample fall. Envelope, tables, routing and numbers: docs/PUMP.md. `tests/test_pump.c`,
`tests/mutate_pump.py`; golden `tests/golden/pump_beat.sha256` (`host/render --instrument --pump-demo`).

## Scope (plan 05-05)

The SIGNAL screen's scope. The app owns an `npiq_scope` (an on word, the index `n`, the decimation phase `ph`, two
rings of `NPIQ_SCOPE_LEN` 256 int16: clean and worn; since 05-07 also the group in progress `k`, `br`, `bc`, `bw` and a
scratch of `NPIQ_ENGINE_CHUNK` int16, 512 B) and attaches it once (`npiq_engine_scope_attach`: zeroes it, off;
NULL detaches). While `on` (`npiq_engine_scope_on`, the UI's side), `bus_chunk` calls `scope_tap` (XIP, through
`NPIQ_FAR`) twice a chunk, in render order:

1. after `npiq_fx_run`, **before** `npiq_wear_run`: the clean ring;
2. after `npiq_limit`: the worn ring (the output before MASTER).

A frame's sample is (L + R) / 2 at full scale 32 768, NaN → 0, saturated to ±32 767 (as the echo's line).

**D2 (05-07): each entry is its group's peak.** The clean call writes every frame of the chunk into the scratch. The
worn call compares each frame with its clean value and keeps, per group of `NPIQ_SCOPE_DECIM` (4) frames, the frame
with the largest |worn − clean| (strictly larger: the earliest on a tie). The group's 4th frame writes that frame's
pair at `(n + w) & 255`. A group runs across chunks (`k`, `br`, `bc`, `bw` carried), so the ring is the same at every
chunk split, and an entry is never smaller in |worn − clean| than the 05-05 point sample (the group's first frame).
The worn call then stores `ph` (the offset of the next group's start) and, last, the index `n + w` (a word the UI
reads; it counts entries, wraps at 2^32). An entry appears only when its group is complete. Turning the scope on
drops a group left open from before (`k = 0`, `ph = 0`; the render does not run the tap while it is off). On, it
costs 135.2 cycles a frame at ×2 (make cost), against 23.9 for the point sample. The tap only reads the mix: every golden is unchanged with the scope on, at every
block size. The UI reads the index, copies the window it wants, reads the index again and keeps the copy only if the
render wrote at most 64 entries meanwhile (docs/UI.md). That test is exact because the render preempts the UI on
one core and finishes each call before the UI resumes; with a render beside the UI it would need `n1 == n0`. Off,
it costs one test a chunk. `tests/test_scope.c`,
`tests/mutate_scope.py`.

## TAPE (plan 06-01)

TRACK 4. The app owns an `npiq_tape` and its line (`NPIQ_TAPE_LEN` int16, 248 KiB since plan 07-04) and attaches them once
(`npiq_engine_tape_attach(e, t, line, n)`: 1 if attached; a NULL state or line, or `n < NPIQ_TAPE_LEN`, leaves the
TAPE off and the engine never calls in). The UI's side: `npiq_engine_tape_arm(e, on)` (a level) and
`npiq_engine_tape_erase(e)` (a counter); both are taken at a call's start. The settings (speed, rev, dub, input) are
TRACK 4's slot in the pattern (`npiq_track_cfg.slot.tape`, a union with the PITCH block: `npiq_pattern_tape_set`;
`npiq_pattern_pitch_set` refuses TRACK 4).

The render: `npiq_tape_begin` once a call (the settings, the requests, the panic), then in `bus_chunk`
`npiq_tape_play` after the pools (its output ducked by PUMP and mixed as TRACK 4, or `npiq_mix_skip` when it adds
nothing) and `npiq_tape_rec` after WEAR, before the limiter. The loop start is TRACK 4's step 0
(`npiq_seq.tape_loop`: its frame in the block, or `NPIQ_SEQ_NO_LOOP`). `npiq_tape_play` also takes the chunk's events
(`e->ev`, `ne`; plan 06-02): TRACK 4's are slices. A TAPE key is not one of those events: `npiq_note_push` writes it
into the TAPE's key word (`key_req`: keys so far, vel, slice; one aligned word, the UI its only writer), and
`npiq_tape_begin` takes it as an event at the call's start, held to the first sample. Its key-up writes nothing. Out
of `take_notes`, the TAPE key adds nothing to KIT + SEQ (docs/BUDGETS.md, 06-02). All three are XIP, through `NPIQ_FAR`.
Heads, first pass, overdub, varispeed, seam and erase: docs/TAPE.md. `tests/test_tape.c`, `tests/mutate_tape.py`;
golden `tests/golden/tape_beat.sha256` (`host/render --instrument --tape-demo`).
The glitch (plan 06-03): `npiq_glitch_push(e, word)` writes the TAPE's `glitch_req`, one aligned word with the UI as
its only writer (window, intensity, mode, reverse, half, press count: `NPIQ_GLITCH_WORD` in core/tape/tape.h). `npiq_tape_begin`
takes it once a call, and `npiq_tape_play` applies it at the first half-rate sample with no crossfade running.
The second read head and its rules: docs/TAPE.md "Glitch". Golden `tests/golden/tape_glitch.sha256`
(`host/render --instrument --tape-glitch`).

## MIDI tap (plan 07-03)

What the render played, at the frame it played it, for MIDI out (app/npiq/midi.c, docs/MIDI.md). The app owns an
`npiq_midi_tap` (its entries `e[0..cap)`, `keep`, the count `n`, the call's frame `pos`, the lost counters) and
attaches it once (`npiq_engine_midi_tap(e, t)`: zeroes `n`, `pos` and the counters; NULL detaches). The app sets
`n = pos = 0` before each `npiq_render` and reads `e[0..n)` right after it, in the same context: a plain list, no
ring, no index to publish.

Each chunk of `instrument_chunk`, after `bus_chunk`, calls `midi_tap_chunk` (XIP, through `NPIQ_FAR`). It merges, in
frame order, and at each frame in this order:

1. the clock pulse (every 16th tick, 24 a beat), only while playing; its frame is where the tick fell
   (`npiq_clock_samples_since`, the chunk's own tempo); `NPIQ_MIDI_START` on tick 0;
2. the KIT's and the TAPE's events of `e->ev` (the sequencer's order; the KIT: the instrument; the TAPE: the step's
   note), note ons only (their offs are the app's: a fixed length);
3. the FM's then the CLOUD's pool events (`route.ev`): ons with the RICOCHET rise rounded to a semitone (half away
   from zero, ±48; the TRACK's own cents are not sent), offs.

Each entry (6 B): `frame` (16 bits, the call's frame: `pos` + the chunk's offset; a call is at most 65 535 frames for
the tap), `kind` (TRACK, `NPIQ_MIDI_ON`, `NPIQ_MIDI_EXT`,
`NPIQ_MIDI_PULSE`, `NPIQ_MIDI_START`), `note`, `vel`, `semis`. `NPIQ_MIDI_EXT` marks a live note whose `npiq_note.id`
has bit 31 (`NPIQ_MIDI_ID_EXT`): one that came in by MIDI, which the app does not send back. The mark rides the KIT
event's step (0xFE for MIDI-in, 0xFF for the panel) and the pool event's pad byte.

Room: a note on is written only while more than `keep` entries are free, an off or a pulse while any is; else it is
dropped and counted (`lost_on`, `lost_off`). The tap never writes past `cap`.

The tap only reads the render's own lists, after the sound of the chunk is made: every golden is bit for bit the same
with the tap attached, at every block size, and the entries (as absolute frames) are the same under every split
(`tests/test_midi_tap.c`: 1, 7, 64, 256, 512, 4096 and random blocks; each KIT hit, FM / CLOUD on and pulse checked
one frame a call against the render's own counters). Cost: one test a chunk when detached; attached, at every event
bound full (88 distinct frames a chunk), 147.8 cycles a frame at ×2 (`make cost`, reported against the reserve, not a
line of its own: docs/BUDGETS.md). The engine grows by the pointer (24 568 of 24 576 B on the target).
`tests/test_midi_tap.c`, `tests/mutate_midi.py`.

## Start at a frame, start at a tick, the TAPE's source (plan 07-04)

`npiq_render_start_at(e, lr, n, master_q12, f, tick)` is called in place of `npiq_render`, from the render's own
context, never from the main loop. It is two `npiq_render` calls split at f, with the start between them, so its
output is `npiq_render`'s at any block split. f < n: frames before f render as before (stopped, or playing on), the
transport starts at frame f, and it returns 1. f ≥ n: the call is a plain `npiq_render`, nothing starts, it returns 0,
and the caller asks again in the next call at f − n.

`tick` 0 is step 0. Any other tick starts at that tick (`npiq_seq_restart_at`, docs/SEQ.md "Start at a tick"),
through one word in the engine, `start_tick`: written only in the render's context, taken by `take_transport` (XIP,
through `NPIQ_FAR`) and zeroed there. The engine grows by that word: 24 572 of 24 576 B on the target.

`play_req` gets a second writer here: the render's context sets it at f, the main loop sets it with `npiq_transport`.
One core, the render preempts the main loop, and each write is one word, so the last write wins whole. The app takes
a pending start back before it stops (`clockin` `start_cancel`), so a stop is never undone by a start already
asked for: a start taken before the stop is stopped by it, a start not taken by then is never taken (07-04 RT
review, RT-01, S3). `npiq_render_start_at` is XIP and reaches the render (RAM code) through `NPIQ_FAR`, as
`npiq_seq_restart_at` reaches `npiq_seq_restart`.

Checked for every f of calls of 256, 64 and 7 frames (`tests/test_start.c`):
- bit for bit the split calls;
- from f on, the start at a block start shifted by f, wherever nothing runs free while stopped (WEAR's wow and noise
  and the TAPE's half-rate phase do run: frames waited before a start move them on, as any wait does);
- f ≥ n starts nothing, playing or not, and the start carries to the next call.

The TAPE's outside source: `npiq_engine_tape_source` (UI side, a level) and `npiq_engine_tape_input` (render side, one
block a call, forgotten at the render's end: n = 0 included). The block is carried across `npiq_render_start_at`'s
split. In `bus_chunk`:
- `npiq_tape_monitor` after `npiq_tape_play`, whenever a block is given;
- `npiq_tape_rec_src` in place of `npiq_tape_rec` while the USB input is weighted in;
- the block advanced a chunk at a time.

On the bus path with no block neither function is called (one test a chunk each). docs/TAPE.md "Source". `tests/mutate_start.py`.

## Rules for every file in core/

1. **C99 only.** The only headers allowed are `<stdint.h>`, `<stddef.h>` and `<stdbool.h>`, plus
   core/'s own. No SDK header, no fm1-base header, nothing from `platform/`.
2. **Nothing that can block or allocate on the audio path.** No `malloc`/`free`, no I/O
   (`printf`, files), no locks, no libm (`sinf`, `expf` …: cost on the target, and results that
   differ between C libraries). `tests/check_core_symbols.sh` enforces this on the object files, for
   host and target.
3. **No mutable globals.** All state lives in `npiq_engine`, which the caller owns. Only `const`
   tables may be global. The symbol check rejects any `B`/`b`/`D`/`d` symbol.
4. **Single-precision float.** The FPU has no double precision, so `double` would be emulated: don't
   use it. Every float constant gets the `f` suffix. Build with `-ffp-contract=off` (no fused
   multiply-add, the same as fm1-base's target flags), so the host computes the same operations as
   the target.
5. **No denormals.** Anything that decays (envelopes, feedback) is forced to 0 below a floor
   (1e-6 for the probe). Whether the pi32v2 FPU flushes denormals is not yet known.
6. **64-bit multiplies.** The AC791N CPU can corrupt a 32×32→64 multiply inlined near narrow loads
   (HANDOFF §3, fm1-base `bsp/docs/CPU.md`). Any such multiply goes through `npiq_mul_u32_u32`
   (`core/util/fixed.c`, `noinline`). Constants folded at compile time (`NPIQ_PHASE_INC_CONST`) are
   fine. Better still: avoid 64-bit products.
7. **No absolute sample counters for timing.** Count down to the next event instead, so nothing
   wraps in a long session.
8. No VLAs, no recursion. Any `n` works without a scratch buffer.

## Building and testing

| Command | What it does |
|---|---|
| `make test` | Builds core/, the tests and the renderer with gcc **and** clang (`build/gcc`, `build/clang`). Runs the tests, the symbol check and the WAV check. Both compilers must produce the same golden hash |
| `make sanitize` | The tests under AddressSanitizer + UndefinedBehaviorSanitizer (and `float-cast-overflow` with clang) |
| `make target` | core/ with JieLi clang 4.0.1 and fm1-base's target flags (`build/target`), plus the symbol check on those objects |
| `make golden` | Regenerates `tests/golden/`. Refuses to overwrite without `GOLDEN_UPDATE=1`; each regeneration is logged in `tests/golden/README.md` |
| `build/gcc/npiq_render --seed S --seconds T --out F.wav` | Renders the fixture to a 24-bit stereo WAV |

**Golden files are bit-exact on the host only.** gcc and clang on x86-64 agree because the core uses
IEEE-754 single precision, no fused multiply-add and no libm, and `FLT_EVAL_METHOD` is 0 (checked by
the tests). Between host and FM-1 the tolerance is set when the device can be measured (after M0).

## The test probe

`core/voice/probe.c` is a fixture for the tests, not an instrument: a quiet 220 Hz sine plus seeded
noise clicks every ~125 ms. The click times come from a countdown and ignore block boundaries, so
splitting a render differently must not change a single bit. Probe mode keeps it for the core golden; the app
plays in instrument mode (03-03). `npiq_render --instrument` renders the demo beat in instrument mode.
