# 07-04 EVIDENCE: external clock and USB audio into the TAPE

## Golden prediction (Task 1, committed before any code)

**Every audio golden and every UI golden stays byte-identical, decision 7 included.** The goldens checked are:
- fixture, kit, fm, cloud (beat and demo), pitch, sound, fx, mix, wear, pump, scene;
- tape_beat, tape_slices, tape_glitch;
- project_v1.bin;
- tests/golden/ui/*.

**Why decision 7 moves no golden.** NPIQ_TAPE_LEN goes from 131 072 to 126 976 half-rate samples (5.94 s → 5.76 s).
The length is read in only three ways:
- as the first pass's cap (`t->w < NPIQ_TAPE_LEN`, core/tape/tape.c:655);
- as the line size at attach;
- as live.c's clamps on the UI side (`len > NPIQ_TAPE_LEN` means empty).

It is never a mask or a modulus. The glitch window is clamped to the loop's `len`, not to NPIQ_TAPE_LEN, and its
17-bit field (131 071) stays at or above the new length (a static assert will pin this).

Every golden that records the TAPE loops TRACK 4 over one bar (`npiq_pattern_tape_demo`: length 16 at 1/16, the demo
tempo), about 2 s, and so does every host script (tape.txt checks `tape_len > 511`). No first pass reaches 5.76 s, so
no cap moves.

**What does move: names and numbers, no recorded data.**
- core/tape/tape.h (NPIQ_TAPE_LEN and its comment);
- core/budget.h (NPIQ_RAM_TAPE 262 144 → 253 952, and the comment);
- the docs that state the length: docs/TAPE.md, docs/BUDGETS.md, docs/CORE.md, docs/APP.md, docs/ALIASING.md;
- the bounds in the ui/stage.c comments.

The tests use the symbol NPIQ_TAPE_LEN (test_tape, test_live lens, test_sanitize, test_midi_tap), and mutate_tape
patches the text `NPIQ_TAPE_LEN`, so none of them needs a new number.

**The other core changes keep the bus path bit-exact:**
- **The start at a frame** is two npiq_render calls split at f (a block split the goldens already pass at blocks 1, 7,
  64, 128, 256, 1000 and random). A plain npiq_render is unchanged.
- **The TAPE's outside source**, with the source on `bus` (the default and every golden): the record pass calls the
  same npiq_tape_rec on the same mix, and the monitor adds nothing (its weight a = 0, so the branch is not taken).
  The output is the same bits.

**If a golden moves, that is a finding, not a regeneration:** stop, name it and the cause here.
