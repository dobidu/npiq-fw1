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
