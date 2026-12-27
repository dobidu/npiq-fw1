# TAPE: the bus recording itself

Plan 06-01 (HANDOFF 5.3, 6). TAPE is TRACK 4. It records the worn master into a RAM line and plays it back as TRACK
4, at another speed, reversed, or overdubbed. Plan 06-02: TRACK 4's steps and keys chop it into slices. The code is in `core/tape/`:

| File | What |
|---|---|
| `tape.h` | the line's size, the settings block (`npiq_tape_cfg`), the state (`npiq_tape`), the API, the Hermite read |
| `tape.c` | attach, the per-call settings (`npiq_tape_begin`), the play pass, the record pass |

## The line

One `int16_t` line of `NPIQ_TAPE_LEN` = 126 976 samples at Fs/2 (22 058.8 Hz): **5.76 s**, 248 KiB, exactly
`NPIQ_RAM_TAPE` (256 KiB and 5.94 s until plan 07-04: 8 KiB went to the USB audio route, decision 7). The app owns
it (`app/npiq/app.c`, a static array, checked against `NPIQ_RAM_TAPE`) and attaches it
once at init with `npiq_engine_tape_attach`; the engine grows only by a pointer. Attach zeroes the line once, outside
the audio path. A line shorter than `NPIQ_TAPE_LEN` is refused (the TAPE stays off: nothing is called).

Scale: a sample is the tap's value × 16 384, so the line holds ±2 (6 dB of headroom over full scale) before the
int16 clamp.

## Source (plan 07-04)

What the TAPE records is its **source**: `bus` (the master after WEAR, as since 06-01: the default, and what every
boot and project load starts on) or `usb`, the computer's audio over USB (fm1-base `APP_USB_ROUTE`:
`plat_usb_audio_in`, stereo 24-bit). The app picks it on SOUND page 2, TAPE in focus, KNOB 1, and passes it with
`npiq_engine_tape_source(e, usb)`, a level taken at a call's start. Before each render the app hands the call's block
to the core (`npiq_engine_tape_input(e, lr)`, NULL when nothing streams or the route is off); the core monitors it
whenever it is given, records it while the source is `usb` or crossfading, follows it a chunk at a time, and forgets
it when the render returns.

- **Record input**: `usb` records (L + R) × 2⁻²⁴ (the mean of the two channels at the bus's full scale 1.0) through the
  same decimator, input and dub ramps, punch and clamp as the bus. The bus keeps flowing to MASTER; it is not recorded.
- **Monitor**: whenever a block is given (the route on), it is heard through TRACK 4's strip at full, whatever the
  source. The input is added to the TAPE's playback before TRACK 4's PUMP duck, level, pan, sends and mute, so PUMP
  and the FX reach the computer's audio too. The platform gives a block only to a render whose computer's audio it no
  longer plays after the app, so the two paths hand over in the same block, with no ramp and no race.
  - Measured at the master with a 1 kHz sine at −12 dBFS (`app/npiq/tests/usbroute.txt`, `tests/check_usb_route.py`,
    in `make app-test`): bus −15.05, usb −15.05, bus again −15.05 dBFS RMS on both sides at MASTER 4096 (and −27.10
    on all three at MASTER 2048); no dip; the largest 2nd difference 167, the steady sine's own. The level is equal
    with TRACK 4's strip at its default (0 dB, centre, no sends, no PUMP) and WEAR off: any other setting of those,
    and the limiter, apply to the monitor and not to the computer played after the app, which is the level change
    left (AC-8).
  - In the core (`tests/test_start.c`, the platform modelled): 2nd difference 0.00023 on, 0.00021 off, the sine's
    own 0.00023 (06-06's restart bound 0.0111).
  - The plan had the monitor on the record's crossfade: the computer then stopped after the app in one block while
    the monitor ramped in over 64 frames (a dip to a third), and going back left two blocks of silence (12 ms)
    before it played after the app again. Found by the measure above at apply; changed (07-04 EVIDENCE).
- **Switch** (the record's input): a linear crossfade of 64 frames (1.45 ms, the input ramp's 32 half-rate samples),
  from wherever the weight is. Measured on the line with a constant half-scale input and TRACK 4 muted: the largest
  step 297 (a ramp of 32 samples about 256, none 8 224). The output is untouched by a source switch (bit for bit).
- **Nothing streaming**: silence is taken (the TAPE records 0); each such call is counted (`ext_missing`).
- **Not saved**: the v1 project format is frozen and a pad byte given a meaning is a major version
  (docs/PROJECT-FORMAT.md), so the source is app state.
- **Bit for bit**: on `bus` with no block, the 06-06 code (`npiq_tape_rec`; no monitor call): every golden is
  unchanged. On `bus` with a block, the record never reads it (the line bit for bit, TRACK 4 muted:
  `tests/test_start.c`).

- **The route** (the app, audit M6): `usb` turns `plat_usb_audio_route` on first (the computer's audio stops playing
  after the render and becomes the TAPE's input), then the core's source. Back to `bus` takes two steps: the core's
  source first (the record's 64-frame ramp out), the route off once two blocks have rendered and the ramp has
  ended; the monitor goes with the route, in the block the computer starts playing after the app again. Renders that wanted the input and got none are counted (`usb_in_null`).

Counters: `src_switches`, `ext_missing` (core); `usb_in_null`, `usb_route`, `usb_src` (app host expects).
`tests/test_start.c`, `tests/mutate_start.py`, `app/npiq/tests/usbtape.txt`.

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
the block, sample-accurate). TRACK 4's length and division set the loop's length; its steps play slices (below).

- **The first pass**: armed, the TAPE waits for a loop start, records one loop with dub forced 0 (whatever the line
  held), and its length becomes the loop's. A pass shorter than 512 half-rate samples (23 ms) is no loop: a new first
  pass starts. A pass that fills the line stops there: the loop is 5.76 s.
- **A cut first pass** (disarmed, stopped, a panic): what was written is the loop; silent until the next loop start.
- **Overdub**: each loop start restarts both heads; the write head writes `in · input + old · dub` in place.
- **When the bar is longer than the line, or the tempo slows**: the write head stops at the loop's end and the
  playback fades out over 32 samples until the next loop start.
- **The seam**: the loop's end and start hold a step unless they were written one after the other. The TAPE keeps
  its weight (`seam`, 0…1): 1 when they were not; each pass that writes through the loop start scales it by its dub
  (what is left of the old step under the new material; dub 0 leaves none). A 64-position window fades the read
  toward 1 − seam near the seam.

## Slices

Plan 06-02 (decisions by Carlos, 2026-12-24: 8 slices, jump and play on, velocity = gain; the rules come from
06-02-AUDIT.md). Every TRACK 4 event of the sequencer (a step, a RICOCHET bounce) and every TAPE key reaches
`npiq_tape_play` with its frame in the chunk. Only TRACK 4's are read (`NPIQ_TRACK_TAPE`).

- **The slice.** The loop is cut into 8 equal slices, recomputed from `len` at every event (no table). Note n plays
  slice k = n mod 8. Forward, the head lands on `(k · len) >> 3` with fraction 0; reversed, on the slice's last
  sample, `((k + 1) · len >> 3) − 1`. From there it **plays on** at the TAPE's speed and direction until the next
  event or loop start. It is a chopper, not a one-shot.
- **The jump.** It is the 06-01 crossfade: the old head fades out over 32 samples as the new one fades in.
- **The velocity.** The slice plays at vel / 127. The slice gain reaches it in exactly 32 samples and holds it. A loop
  start brings it back to 1, and so do an erase and a first pass's end. RICOCHET's rise is not used.
- **When.** An event lands on the first half-rate sample at or after its frame. One on a chunk's odd last frame lands
  at the next chunk's first sample, so any block split gives the same output. Several events on one sample: the last
  one wins.
- **The loop start.** It still restarts the head (`NPIQ_TAPE_HEAD`) with gain 1. An event on the loop start's own
  sample wins over it: one jump, from where the head was. A step 0 moved off the grid by DRAG or JITTER is a second
  jump in the bar: the loop start is the TAPE's clock, the step is the player's.
- **During a crossfade.** An event that lands while one runs is held and taken when it ends (at most 32 samples,
  1.45 ms, late; `slice_late`). The newest held event wins. One old head is all there is: restarting a running
  crossfade would drop the old head's share in one sample. The hold also bounds the jumps to 5 a chunk.
- **Under the write head.** While the TAPE overdubs, a forward slice start inside the zone and the window behind it
  (`NPIQ_TAPE_UNDER` = 234 half-rate samples behind the write head), or less than `NPIQ_TAPE_HEAD` ahead of it, lands
  `NPIQ_TAPE_HEAD` ahead of the write head instead, as the loop start does (`slice_near`). At 100 % the two heads move
  together, so a slice there would read the zone and be silent to its end. The case is a step that plays its own
  slice at its own time, DRAG up to +10 ms. Reversed, or not writing: the start as given.
- **Skips.** An event while the TAPE is empty, in its first pass, stopped or erasing changes nothing and is counted
  (`slice_skips`), on the quiet early return too.
- **DEVIATION.** DRAG, JITTER, chance, conditions, locks and RICOCHET act on TRACK 4's steps in the sequencer, as on
  the other TRACKS. A bounce retriggers its slice at its decayed velocity.
- **The boot pattern.** The app boots with TRACK 4's steps off (`npiq_pattern_tape_clear`; Carlos, the 06-02
  checkpoint, M6 (a)): the first loop recorded plays whole. TRACK 4's length and rate stay, so the loop clock is the
  demo beat's (7 steps at 1/32).
- **A TAPE key** (KEYS with focus TAPE: white key w plays slice w mod 8) is an event at the start of the next render
  call, ahead of that call's sequencer events (one of those on the call's first sample wins over it). It reaches the
  TAPE as one word, `key_req` (keys so far << 16 | vel << 8 | slice), written by `npiq_note_push` and taken by
  `npiq_tape_begin`; a panic before the call drops it. It still goes through the note queue (silent there), so REC
  records it as a TRACK 4 step with its note. Its key-up writes nothing. This route keeps it out of the render's note
  loop, which is KIT + SEQ's line (docs/BUDGETS.md, 06-02).
- **Re-recording.** While armed, the record tap takes the master with the TAPE in it, so the chop is recorded and the
  next pass chops the chopped. That is the TAPE's thesis; the golden disarms first, so it chops a fixed loop.

The counters are read by the UI and the tests, and written only by the render: `slices`, `slice_last`, `slice_skips`,
`slice_late` and `slice_near`. New state in `npiq_tape` (the app's .bss, not the engine): the slice gain, its target,
step and samples left, the held event, the key word and the keys taken (+48 B).

## Glitch

Plan 06-03 (decisions by Carlos, 2026-12-25; the rules come from 06-03-AUDIT.md, G1–G6). ARP held is the glitch
LAYER (docs/CONTROLS.md). A gesture acts on the TAPE's playback only. It never records by itself, never touches the
loop's clock, and leaves the other TRACKS alone.

- **Two read heads.** The flow head (`fl`) keeps the TAPE's time. During a gesture it moves on silently at the
  TAPE's speed, and loop starts and slices move it, not the sound (G2: no crossfade, no hold). The sounding head
  (`rd`) plays the gesture. The release crossfades back to the flow head, so the loop comes back in time, as if
  it had played all along.
- **Freeze** (key 1) repeats a window of `NPIQ_TAPE_FREEZE` = 1 024 half-rate samples (46 ms) from where the flow head
  was.
- **Repeat** (keys 2–6) repeats a window of 1/4, 1/8, 1/16, 1/32 or 1/64 at the app's tempo, from the press, with no
  quantize. The window is clamped to [2 × `NPIQ_TAPE_XF`, `len`]. At 124 bpm 1/4 is 10 674 half-rate samples and 1/64
  is 667. Between freeze and repeat, the last key pressed and still held wins. A fresh press of the same key
  re-takes the window from the flow head.
- **Reverse** (key 7) and **half speed** (key 8) stack on the rest or play alone. They change the sounding head's speed:
  s × k, with k = 1 − p / 254 for half (0.5 at p = 127) and negated for reverse. With freeze or repeat, a backward window
  ends at the press, so the sounding head plays back into what was just heard. A change of speed alone does not jump.
- **The wrap.** Once the sounding head has gone a window's length from its start, it jumps back by one window. The jump
  is 06-01's crossfade, and its old head keeps moving at the gesture's speed (G5).
- **The level.** The intensity p is fixed at 127 until M0 (`APP_GLITCH_PRESSURE`; the key's pressure replaces it).
  Freeze and repeat play at p / 127. Reverse and half alone play at 1. The sounding gain has its own slew. A slice
  during a gesture sets the flow's gain, which the release brings back (G1).
- **The windows and the zone** follow the sounding head (G3). Recording during a gesture (7a: an armed TAPE keeps
  recording) prints the gesture into the loop. A frozen head inside the write head's zone fades as the 06-01 window
  says. `test_glitch_rec` measures that dropout at 8 phases, at 141 % and 50 %: at most 568 half-rate samples in a
  row (26 ms) under half gain. At 100 % the two heads keep their distance and nothing fades.
- **The word.** The UI writes one aligned word, `glitch_req` (`npiq_glitch_push`). Bits 0–16 hold the window,
  17–23 p, 24–25 the mode (3 plays as repeat), 26 reverse, 27 half and 28–31 the press count. `npiq_tape_begin`
  takes it once a call. It applies at the first half-rate sample with no crossfade running, so any block split gives
  the same output. A word that arrives while a crossfade runs waits for it (`glitch_late`).
- **Skips.** A press while the TAPE is empty, stopped or erasing changes nothing and is counted (`glitch_skips`). A
  stop, an erase or a panic ends a gesture, and the press that was held is not taken again (G4).

The counters are read by the UI and the tests, and written only by the render. They are `glitches` (takes that
jumped), `glitch_skips`, `glitch_late`, `glitch_wraps` and `glitch_mode`: 0 for the flow, otherwise (1 + mode) |
4 for reverse | 8 for half. The new state in `npiq_tape` (the app's .bss) is the flow head, the gesture's flags, the
window, the factors and the word (+72 B; `sizeof(npiq_engine)` unchanged).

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
- **Punch in and out** (plan 06-06): an arm mid-loop while playing fades the write in over NPIQ_TAPE_RAMP (32
  half-rate samples), s = old + pw × (in × input + old × (dub − 1)), with pw going 0 → 1. A disarm from overdub while
  playing keeps the write head writing for 32 more samples (the tail) while pw falls to 0; rec is already IDLE, so
  the screens show idle for those 1.45 ms. A re-arm in the tail rises from where pw is. At pw = 1 the write is the
  steady one, bit for bit. A first pass is never faded: its ends are the loop's seam. A stop, a panic or an erase
  cuts the write at once (no tail). Through the loop start, the seam's weight takes what the write keeps of the old,
  1 + pw × (dub − 1). The record decimator runs whenever the TAPE plays, so an arm finds it primed.

## Silence

Nothing moves the bus while the TAPE is empty and unarmed: the play pass skips the chunk (moving its counters on as
the samples would), the mix channel ramps without adding (`npiq_mix_skip`), and every older golden is bit for bit
with an empty TAPE attached.

## Placement on the FM-1

`tape.c` is XIP (not `NPIQ_HOT`): the render calls it through `NPIQ_FAR`, `npiq_tape_begin` once a call and
`npiq_tape_play` / `npiq_tape_rec` once each a chunk, from `npiq_render` and `bus_chunk` (fm1.toml's
`ram_code_allow`). Its cache cost on the device is an M0 item, as the CLOUD's. To make room in RAM code, the seldom
paths `npiq_seq_stop`, `npiq_kit_silence` and `npiq_pump_panic` moved to XIP too (once per stop or panic).

## On the screens

The UI reads the TAPE without waiting on the render (plan 06-04; docs/UI.md "The TAPE on the screens"):

- **Words**, each a volatile 32-bit read: `len`, `rec`, `w`, `rd.i`, `gon`, and with a gesture `fl.i`, `gws`, `gn`,
  `glitch_mode`; `firsts` and `erase_ack` to know when the loop changed. A position is clamped into `[0, len)`
  before it is drawn, so a read between two writes draws a wrong place for one frame, never out of the loop.
- **The line**, read volatile, 32 buckets of 256 per UI cycle (`live_tape_scan`): at the largest loop a call reads
  about 1/8 of it. The scan starts over when `len`, `firsts` or `erase_ack` changes; while the TAPE writes, the
  buckets show what the line holds at the moment of the read.
- **The settings** from the pattern's TAPE block (`speed`, `rev`, `dub`, `input_off`), not from the engine.

Nothing here touches the audio thread: no lock, no flag, no extra word in `npiq_tape`.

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

06-02's slices took it to 1 022.4. 06-03's glitch takes it to **1 147.2**: the play loop's costliest half-rate sample
goes from 831 to 860 cycles, the gesture's step (`tape_glitch_step`, out of line: the flow head's move and the wrap) adds
85.0, and a gesture word joins the events (6.0 in all). docs/BUDGETS.md "TAPE glitch".
06-06's punch fade takes it to **1 199.9**: the play loop's costliest half-rate sample goes from 860 to 904, the
record's from 119 to 136. These are static upper bounds; the seam and fade branches are counted on every sample.
docs/BUDGETS.md "TAPE punch".

Reported, not a gate (plan 06-01; the M0 calibration decides, as for FM and CLOUD). TRACK 4's mono mix pass is in
MIX, its duck in PUMP (both count 4 TRACKS now). docs/BUDGETS.md "The TAPE".

## Aliasing

docs/ALIASING.md "Phase 6": the decimator passes; the clamp, the Hermite's images, the half-band's transition and
the varispeed fold are over the threshold, each with its cause and a costed remedy. The forward head first
started at D's fraction, which made the read at 100 % a low-pass (−13 dB at 10 kHz); T1 moved it to the integer 3.

## Audits

Phase 6 closes with the same audits as phases 4–5 (plan 06-05):
- **Aliasing**: docs/ALIASING.md "Phase 6" (06-01's grid: R1–R3, P1) and "Phase 6 close" (06-05: P2, J1). The
  closing table is T1–T5, P2, J1 and R4.
  - **J1**: every jump (slices, windows, gestures, loop starts, slices under DUB) is under 06-01's restart bound.
  - **R4**: a punch-in mid-loop printed an unfaded step into the line (06-05). Plan 06-06 fixed it with the punch
    fade and the primed decimator; alias-phase6 gates it.
- **RT**: 06-05-EVIDENCE.md's report covers every function reachable from `npiq_render` / `bus_chunk`, the UI's
  writers (`npiq_note_push`, `npiq_glitch_push`, arm, erase, panic) and its readers (`live_tape_scan`,
  `live_tape_fill`, `tape_frame`). It states the load and store widths from npiq.dis.
- **Mutants**: `tests/mutate_tape.py` (the core) and `tests/mutate_live_tape.py` (the screens' read side).

## Demo

`make demo-tape` writes `build/demo-tape/`: the tape_beat stages (the first pass, the overdub at 50 %, 50 % speed,
reversed) and 60 s armed at dub 100 %, input 100 % (the clamp count printed); `tape_slices.wav` (06-02);
`tape_glitch.wav` (06-03): freeze, repeat 1/4 → 1/64, reverse, half speed, and repeat 1/16 reversed with the TAPE
armed (7a). That last segment is in the WAV only: the golden `tape_glitch` (`--tape-glitch`) keeps the TAPE disarmed.
