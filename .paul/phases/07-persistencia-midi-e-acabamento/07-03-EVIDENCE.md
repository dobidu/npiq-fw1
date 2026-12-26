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
