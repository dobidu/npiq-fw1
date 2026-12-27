# 07-03 Evidence: MIDI in and out

## Golden prediction (before the core change runs)

The core change of Task 1 only reads what the render already computed:
- `npiq_engine.mtap` (new pointer, NULL by default) and `npiq_engine_midi_tap()`.
- `instrument_chunk` reads `seq.clock.tick` before the sequencer's block and, when a tap is set, calls the XIP
  `midi_tap_chunk` through NPIQ_FAR after `bus_chunk`; the call writes only the tap.
- `route_live` keeps the note's MIDI-in mark (`npiq_note.id` bit 31) in the live entry's `pad`, and `route_chunk`
  copies it to the chunk's event; `take_notes` marks a KIT note from MIDI in with step 0xFE (0xFF before). No voice
  reads `pad`, and nothing reads a live KIT event's `step`.

Prediction: **every audio golden byte-identical** with no tap (all existing goldens) and with a tap (the new tests
render the goldens' patterns with a tap and compare the hashes), **every UI golden byte-identical**, under gcc and
clang. `sizeof(npiq_engine)` 24 564 → 24 568 (of 24 576). Cost: `npiq_render`'s own code grows by one load and one
store a chunk and one compare-and-branch; `route_chunk` by one load and one store per live note. KIT + SEQ is at
3 062.7 of 3 063: if `make cost` puts it over, STOP (plan rule) and the numbers go to Carlos.

## Task 1 results (host and target build; nothing installed)

Prediction held: every audio and UI golden byte-identical under gcc and clang (`make test`); with a tap attached the
sound is bit for bit the same at blocks 1, 7, 64, 256, 512, 4096 and random (`tests/test_midi_tap.c`).
`sizeof(npiq_engine)` 24 568 of 24 576 on the target.

| AC | Test | Result |
|---|---|---|
| AC-1 tap = render | `test_midi_tap`: identity (3 demos x 7 splits), live notes and their MIDI-in mark, frame-by-frame reference against the render's counters (KIT hits per instrument, FM / CLOUD ons, pulses, the rise's semitone), every pool note ends off after STOP, one Start, 24 pulses a beat, the room rule | 1 112 312 checks, 0 failed |
| AC-2 out timing | `test_midi` test_line: due = start + frame x 544 + L across the clock's wrap; +-1.98 ms call jitter moves nothing; 3 ms re-locks (counted); peek holds until due | pass |
| AC-2b off before on, orphans | test_owed, test_retrig, test_fifo_full | pass |
| AC-2c the ring's room | test_room: offs and the Stop always fit, ons refused first, counted | pass |
| AC-3 clock out | test_clock: FA before the first F8, the offs then FC at stop; the all-off request | pass |
| AC-5 / AC-7 in, CC map | test_parse, test_cc (map and inverse, scales round trip, rounding) | pass |
| end to end | test_engine: the SCENE demo through tap and ring with a 10 kHz consumer: no off without its on, every note ends off, due order, none late, nothing lost | pass |

Mutation: `tests/mutate_midi.py` 55 of 55 caught (two equivalent mutants documented in the script, not run).

RT review (/rt-safety-reviewer): approved with S2/S3, all three applied — RT-01 barrier before `e->mtap`; RT-02
`midi_take`'s cost bounded and reported (the short-off scan replaced by a FIFO with generations, O(1); the owed
count a counter); RT-03 single writers documented. Also found by `make app-device`: the XIP tap called the RAM
`npiq_clock_samples_since` directly (relocation out of range); now through `NPIQ_FAR`.

Cost (`make cost`, static upper bounds, every branch counted; reported, not a gate):

| | cycles/frame x2 |
|---|---|
| KIT + SEQ (line 3 063) | 3 062.6 (was 3 062.7) |
| core tap, every event bound full (88 frames a chunk) | 147.8 |
| app `midi_take`, 24 pool events + 8 others, 64 FIFO pops, 80 offs | 245.0 |
| MIDI in all, against `NPIQ_CYC_RESERVE` 407 | 392.8 (14 left) |

RAM (`make app-device`, built only): `.app_ram` 45 852 of 46 080 (+68: `instrument_chunk`'s tick read and
call, `route_*` marks; 228 left); SRAM free 9 440 (was 9 520; 8 192 kept spare). Image 263 484 B.

## Task 2 results (host and target build; nothing installed)

The app speaks MIDI (docs/MIDI.md, docs/APP.md "MIDI").

| AC | Where | Result |
|---|---|---|
| AC-3 no hanging note | test_midi test_room / test_clock (STOP: every owed off then FC; the all-off), test_midi_tap test_balance (the render releases every pool note), midi.txt (STOP: owed 0, FC; slot load and panic call the all-off) | pass |
| AC-4 notes in | midi.txt: KIT kick, FM on/off, CLOUD velocity-0 off over TRS, TAPE slice, channel 9 / unmapped / not-held off ignored, recorded when armed, `expect_no_out` for each | pass |
| AC-5 CC map | midi.txt: CC 20, 21, 22, 23, 102, 110, 14, 15, 123 land in the nearest SCENE with the knobs' clamps; 3 unmapped; no CC sent back (also not what the morph moved); the panel's JITTER and cents turns send `B1 15 0D` and `B1 16 72`, one each; test_midi test_cc: map / inverse, in(out(v)) = v | pass |
| AC-6 PC | midi.txt: PC 2 loads slot 3 while playing; PC 16 ignored; PC 0 refused while a save waits (slot_refused 1) | pass |
| AC-7 clock | midi.txt: FA before the first note, > 370 F8 in 4 bars, FC at STOP; clock in counted (midi_rt_in 2) | pass |
| AC-9 | midi.txt `midi_deaf 1`: due packets discarded (> 10), nothing waits, nothing owed; back: owed forgotten (no off without its on: midi_out.txt pairs 135/135, 88/88, 33/33); BLE counted; at most 32 messages a frame, 4 packets a tick | pass |

`build/app/midi_out.txt` (midi.txt's run, 519 messages) is the checkpoint's 4 bars and the rest.

**Found by the host script and fixed:**
- Notes owed while nobody listened had their ons dropped. When the listener came back, their offs went out without
  an on. Now a listener coming back forgets what was owed (`midi_forget`), and test_midi checks it.
- A CC that came in moved other mapped values: the morph moves every SCENE value. Those values were sent out as
  panel edits. Now everything a CC in moved is left unsent.

**The simulator's re-locks:** the simulator renders at 44 100 frames/s, while the line runs at 24 MHz / 544
(44 117.6). They drift 0.4 ms a second apart, so the line re-locks every 5 s or so (midi.txt allows it). On the FM-1
the audio and the clock share the crystal.

**RAM:** see docs/BUDGETS.md "Plan 07-03". SRAM free 8 208 B after Carlos's option (a): the tap's frame is 16 bits
and the tap holds 24 entries.

**More checks added after the AC review:**
- AC-2 / AC-20 host figure: test_midi test_engine plays 64 bars at 124 BPM with each render call's start ±1 ms off and
  a 10 kHz consumer. 15 700 packets: each went out between its due time and **0.099 ms** after it, in due order, with
  **0 re-locks**. Out − render = L (11.61 ms) − that call's start jitter: the line takes nothing from the jitter.
- AC-7: test_midi_tap test_tempo, 40 → 300 → 120 → 300 → 40 BPM. Every call's pulses equal the ticks on a multiple
  of 16 that it passed.
- AC-9: midi.txt `midi_qblock 1`, the live queue full. The note on is dropped and counted; the note off is kept and
  goes once the queue takes it.

**The tick:** `app_tick_fast` costs at most 241 cycles a tick (4 packets; `plat_midi_rt` not counted). At 360 MHz
that is **0.67 µs** a tick, 0.7 % of the CPU at 10 kHz. It is XIP, like fm1-base's `midirt_app`: `ble = false`, so the
flash is always readable, and `plat_midi_rt` / `plat_ticks24` are XIP themselves.

**RT review, second pass (/rt-safety-reviewer, the whole path):**
- The render tap: XIP through `NPIQ_FAR`; RAM code reaches XIP only by pointer.
- `app_render`: `plat_ticks24`, a bounded shift of at most 24 entries, `midi_take` (bounded, costed).
- The tick: reads the ring's index (volatile), then a barrier, then the entry. It is the only writer of `r`,
  `sent_pkts` and its own counters.
- Words with one writer each:
  - `all_off_req`, `forget_req`, `midi_listen`, `midi_tape_req`: the main loop;
  - `w` and the producer's state: `midi_take`.
- The main loop: `plat_midi_in`, `plat_midi_send`, `plat_midi_out_room` / `plat_midi_out_link`, `npiq_note_push`.
  Nothing blocks the render.
- No allocation, lock, printf or flash in the render or the tick.
- Black box, stated: fm1-base's `usb_midi_rt` behind `plat_midi_rt`. Its contract (plat.h): from the tick only, 0
  when 8 wait.
- Verdict: approved, no S1 / S2 / S3 open.

Mutation `tests/mutate_midi.py`: **56 of 56** caught after option (a).
Checks: gcc / clang test, sanitize, target, cost, ui-rules, app-test (midi.txt), app-device (built only, not
installed), emu-smoke (`unshare -rn`, a hint): all pass. Every audio and UI golden byte-identical.
