# 06-02 EVIDENCE: TAPE slices

Plan: `.paul/phases/06-tape-e-glitch/06-02-PLAN.md` (a28e091, audited 30f754e). Skills: /dsp-implementer,
/rt-safety-reviewer (Task 1), /aliasing-auditor (Task 2). Nothing was installed on the FM-1: `make app-device` builds
only.

## Runs (all rc=0)

| run | result |
|---|---|
| `make test` (gcc and clang) | rc=0; `test_tape` 250 checks, 0 failed, both compilers; 28 audio goldens ok (14 × 2 compilers, `tape_slices` new); 30 UI scenes ok; the AC-15 wear sweep ok |
| `make app-test` | rc=0; simulator scripts ok, `tape` with the slice scenario (below) |
| `make sanitize` | rc=0 |
| `make ui-rules` | rc=0 (no new UI string) |
| `make target` | rc=0; `sizeof(npiq_engine)` 24 532 (unchanged) |
| `make app-device` (built, NOT installed) | rc=0; `.app_ram` 45 464 B of 45 568 (104 B left; was 45 444); image 244 412 B (was 243 480); SRAM free 10 672 B (was 10 736; 8 192 kept spare) |
| `make cost` | rc=0; KIT + SEQ 3 062.6 of 3 063 (unchanged); TAPE reported (below) |
| mutation (all 13 scripts) | 410 of 410 caught; `mutate_tape.py` 101 of 101 (30 new slice and key mutants); after M6 (a) again 101 of 101 |
| `make demo-tape` | rc=0; `tape_slices.wav`: len 42 695, 77 jumps, 0 skipped, 0 late, 0 near |
| `unshare -rn make emu-smoke` | pass (a hint): audio correlation 1.0000 with host_instrument.wav |

## Goldens: prediction and actual

Prediction (AC-4, committed with the plan): every older audio golden bit for bit, `tape_beat` included, because in
every older scenario the TAPE is empty (TRACK 4's events skipped) and `npiq_pattern_tape_demo` clears TRACK 4's steps.

Actual: all 13 older audio goldens bit for bit, gcc and clang, at every block size each check runs; `tape_beat`
206757f0…. The 30 UI scenes unchanged. New: `tests/golden/tape_slices.sha256` (32d9d299…,
`host/render --instrument --tape-slices --seconds 12`), checked at blocks 1 7 64 128 256 1000 and random, gcc = clang.
It was created with `make golden-tape-slices` (new file, no GOLDEN_UPDATE).

## Acceptance criteria

- **AC-1** satisfied. `test_slice_start` (8 slices × forward / reversed × speeds: exact start, fraction 0, the gain
  reaching vel/127 in exactly XF samples), `test_slice_landing` (A1: every frame of a chunk, odd last frame to the
  next chunk, two events on one sample: the last wins, block sizes 1/7/64/256/1000/random identical),
  `test_slice_near` (A3: overdubbing at 100 %, starts 0/88/232 behind the write head land HEAD ahead, bit for bit the
  no-event output at vel 127), `test_slice_late` (A2: the second of two close events waits exactly XF; a burst every
  3–40 frames: 2nd difference under 06-01's restart bound; a live key inside a crossfade held and counted late),
  `test_slice_gain` (level vel/127 to 1e-6 over > 2 000 samples).
- **AC-2** satisfied. `test_slice_loop`: the loop start alone restarts at HEAD; an event on its own sample is one
  jump from where the head was (the head placed elsewhere first by a slice, so the loop start crossfades); a step 0
  moved by DRAG is a second jump (A7). `test_slice_skips`: empty, first pass, stopped, erasing, on the quiet return
  and on the per-sample path while fading; L follows a new first pass and an erase.
- **AC-3** satisfied, with the deviations below. `test_slice_engine`: every TRACK 4 event of a DRAG / JITTER /
  chance / RICOCHET pattern reaches the TAPE (> 60 events, > 6 bounces), a live key plays its slice, stopped it is a
  skip, its key-up nothing, a panic drops it, a key is taken once, the key word clamps vel and masks the slice.
  `app/npiq/tests/tape.txt`: the boot pattern chops the recorded loop (`tape_slices` 54, last slice 4); STEPS on
  TAPE: step 2 gets note 50; KEYS: white keys 5, 9, 3 (after OCT+) play slices 5, 1, 3; with the notes armed, a key
  becomes a recorded TRACK 4 step with note 54.
- **AC-4** satisfied: goldens above; `sizeof(npiq_engine)` unchanged; `.app_ram` within its line; cost below; RT
  review below; mutants above.

## Cost (`make cost`; docs/BUDGETS.md "TAPE slices")

| | before (30f754e) | after | change |
|---|---|---|---|
| TAPE (`NPIQ_CYC_TAPE` 100, reported) | 851.5 | 1 022.4 | +170.9 |
| play loop, costliest half-rate sample | 701 | 831 | +130 |
| TRACK 4's event scans (EV_MAX a chunk) | — | 8.4 | |
| `tape_slice` × 5 a chunk | — | 3.6 | |
| KIT + SEQ (line 3 063) | 3 062.6 | 3 062.6 | 0 |
| whole render x2 (4 496, reported) | 9 347.3 | 9 518.2 | +170.9 |

`tools/cost/render_cost.py` now tells the event scans (leaf loops comparing a TRACK byte with 3) from the quiet
settle's clearing, and fails if it does not find 3 and 1. The landing block is counted on every half-rate sample at
its costliest path; a per-event model would be tighter and is not built. `npiq_tape` 1 760 → 1 808 B on the target.

## RT review (/rt-safety-reviewer)

Entry: `npiq_render` → `bus_chunk` → `NPIQ_FAR(npiq_tape_play)`; `npiq_tape_begin`; UI side `npiq_note_push`.
- A (forbidden): no allocation, lock, I/O, printf, flash or libc in the slice path. `tape_due`'s loops are bounded
  by `ne` ≤ `NPIQ_ENGINE_EV_MAX` (63) and share one cursor; `tape_slice` is constant time (k·len < 2^20, no divide).
- C (sharing): `key_req` is one aligned word, written only by the UI (`npiq_note_push`), read once a call by the
  render; `key_ack` and `held` are the render's. The counters are volatile, written only by the render. A key
  overwritten before the render takes it is lost (last wins), never torn.
- D (numeric): the slice gain is never subnormal (vel ≥ 1 → ≥ 1/127; 0 exactly); it lands on its target exactly.
- Verdict: approved, no S1/S2/S3.

## Aliasing (/aliasing-auditor)

docs/ALIASING.md "Slices (plan 06-02)": no new nonlinear path (the jump is 06-01's linear crossfade, the gain a
linear ramp); no new grid or threshold case; T1–T5 cover the slices.

## Deviations

1. **The TAPE key's route.** The plan put the key in `take_notes` as a live event at offset 0. Any code there or in
   `pools_live` moved `npiq_render`'s register allocation and KIT + SEQ to 3 064.0–3 064.5 against its line 3 063,
   which moves only with Carlos. The key now goes from `npiq_note_push` (UI side) into one TAPE word, `key_req`,
   taken by `npiq_tape_begin` as an event at the call's start, held to its first sample under the same rules (A2,
   A4; a panic drops it). The note still goes through the queue (silent, stamped), so REC records it. KIT + SEQ is
   unchanged; `take_notes` is as at 06-01. A sequencer event on the call's first sample wins over a key.
2. **White keys.** The plan said "code key index i gives note 48 + i mod 8". Then black keys would play slices and
   the white keys would skip slices. Built: white key w (0-based) plays slice w mod 8, and black keys play nothing.
   This matches STEPS, where step k is the k-th white key. **To confirm at the checkpoint.**
3. **The boot pattern's TRACK 4 note is 60, not 0.** The steps chop slice **4** seven times a loop, not slice 0
   (tape.txt measures 54 jumps, last slice 4). This is M6, below.
4. **A redundant term removed.** The FIRST term of `tape_noslice` never fired: a first pass runs only with len 0.
   The term is gone, and the reason is in `mutate_tape.py`.
5. `test_tape`'s `eng()` harness runs the demo beat, so TRACK 4's steps there now slice. Its checks did not move.
6. A held event replaced by a newer one is not counted separately (`slice_late` counts holds).

## For the checkpoint

1. Listen to `build/demo-tape/tape_slices.wav`. At 0–3.9 s, the first pass and the overdub. From 4.08 s, TRACK 4
   chops the loop into a re-ordered bar: DRAG +4 ms, JITTER 30, chance 70 % on two steps, a RICOCHET on step 9.
   From 8.16 s, the same reversed. Listen for clicks at the jumps, for the velocity accents, and for the bounce.
2. A7: is a step 0 moved off the grid by DRAG or JITTER, which gives two jumps in that bar, acceptable as heard?
3. **M6:** the boot pattern's TRACK 4 steps (note 60) chop slice 4 seven times a loop once a loop is recorded. Choose
   one:
   - (a) the app clears TRACK 4's steps at boot;
   - (b) keep them.
4. **M5:** REC with focus TAPE arms the TAPE, never the notes. A TAPE key becomes a step only with the notes armed
   on another focus first. Keep this?
5. Confirm the white-key mapping (deviation 2) and the key route (deviation 1).
6. Cost: TAPE goes 851.5 → 1 022.4, reported, not a gate. RAM: `.app_ram` has 104 B left.

## Checkpoint (Carlos, 2026-12-24)

"1) aprovada; 2) aceitável; 3) a; 4) ok; 5) ok":
1. `tape_slices.wav` approved.
2. A7 (a step 0 off the grid: two jumps) acceptable.
3. M6 (a): the app boots with TRACK 4's steps off. Applied: `npiq_pattern_tape_clear` (core/seq/demo.c), used by
   `app_init`, by `npiq_pattern_tape_demo` (same output: `tape_beat` and `tape_slices` bit for bit) and by
   `ui_render --scene demo` (the app's boot screen reference; not one of the 30 UI golden scenes, none moved).
   `app/npiq/tests/tape.txt`: after the recording, 0 slices and TRACK 4's steps off; the STEPS part then turns step
   3 on (note 50) and off. A mutant of the flags' clearing is equivalent (a step turned on in STEPS gets flags 0;
   noted in `mutate_tape.py`).
4. M5 kept: REC with focus TAPE arms the TAPE only.
5. The white-key mapping and the key route (deviations 1, 2) confirmed.

After the change: `make test` rc=0 (every golden bit for bit), `make app-test` rc=0 (the boot screen equals the new
`ref_demo.png`), `make sanitize` rc=0, `make app-device` rc=0 (`.app_ram` 45 464 B, image 244 448 B, SRAM free
10 672 B), `unshare -rn make emu-smoke` pass, `make cost` unchanged (KIT + SEQ 3 062.6).
