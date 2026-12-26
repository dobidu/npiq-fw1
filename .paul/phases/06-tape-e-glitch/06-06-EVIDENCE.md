# 06-06 Evidence — punch-in/out without a step (R4)

## Golden prediction (committed before any core/ edit, AC-1)

Implementation planned (06-06-PLAN.md, audited):
- **A:** a punch weight pw. It ramps 0→1 over NPIQ_TAPE_RAMP (32 half-rate samples) at an arm mid-loop while the
  TAPE plays. At a disarm from DUB while playing it ramps 1→0 over 32, with a tail that keeps writing for those 32.
  pw = 1 writes with the old expression.
- **B:** the decimator runs whenever the TAPE plays.

How the three TAPE goldens drive the TAPE (host/render.c):
- `npiq_engine_tape_arm(&eng, 1)` and `npiq_transport(&eng, 1)` both run before the first render call. The first
  `npiq_tape_begin` sees armed and playing with len 0: WAIT, then FIRST at the first loop start.
- The only disarm is at frame 180007 (NPIQ_TAPE_DEMO_SLOW = NPIQ_TAPE_SLICES_ON). It falls mid-pass, in DUB, while
  playing. No golden re-arms afterwards (`--tape-glitch-armed` is demo-only).

Prediction:

| Golden | Moves? | Why | First differing frame |
|--------|--------|-----|-----------------------|
| tape_beat (206757f0) | yes | A: the disarm at 180007 gets a 32-sample tail: the line, the zone and the window at the read head change | ≥ 180007 and < 180007 + 441 (within 10 ms of the disarm); frames 0..180006 bit for bit |
| tape_slices (32d9d299) | yes | the same disarm at 180007 (NPIQ_TAPE_SLICES_ON) | same bracket |
| tape_glitch (aac30ed1) | yes | the same disarm at 180007 | same bracket |
| every other audio golden (kit, fm, cloud, cloud_demo, pitch, sound, mix, wear, fx, pump, fixture) | no | the TAPE is attached but never armed: B runs the decimator, whose state never reaches the output; nothing is written | bit for bit |
| 34 UI scenes | no | no app/ or ui/ change; enum npiq_tape_rec keeps its 4 values | bit for bit |

Correction to the plan's text, made before any code. The plan said B moves the first pass's first samples. It does
not: in every golden the TAPE is armed and playing from the first call, so the decimator already ran from frame 0. B
moves no golden. Its effect shows only when the TAPE plays disarmed and is then armed: test_punch and the J1 punch-in
row.

If a golden outside this table moves, or a first diff falls outside the bracket, the work stops for an explanation;
nothing is regenerated.

## Baseline (before the change)

- sizeof(npiq_tape) = 1888 B (host gcc, x86-64).
- "Before" WAVs: /tmp/claude-1000/s/437136671739/scratchpad/before/ (demo-tape's four WAVs, plus the three golden
  renders g_*.wav, whose hashes match the committed goldens).

## Golden result against the prediction

The goldens that moved are exactly the three predicted, and every other audio golden passed in `make test` (gcc).
For two of the three, the first differing frame fell outside the predicted bracket. The work stopped there and the
cause was found before anything was regenerated.

| Golden | Old → new | First differing frame (block 256) | Frames differing | In bracket? |
|--------|-----------|-----------------------------------|------------------|-------------|
| tape_beat | 206757f0 → c88473b1 | 180008 | 657 | yes |
| tape_slices | 32d9d299 → 81ce2726 | 385041 | 1288 | no (later) |
| tape_glitch | aac30ed1 → 0bad5489 | 265392 | 431 | no (later) |

**Why two fall later.** A debug copy of host/render.c, kept in the scratchpad and not committed, was rendered with
the old tape.c and the new one at --block 1. The old one's hashes match the old goldens. It logged the read head
every frame and dumped the line at the end.

- In all three runs the line differs only at positions 4615–4643. Those are the tail's 32 positions: w = 4615 at
  frame 180007, len 42695. Nothing else in the line moves.
- At 100 % speed the read head runs NPIQ_TAPE_HEAD ahead of the write head. It reads each tail position before the
  tail rewrites it. The change is heard only on the next read of 4615–4643:

| Golden | Next read of the tail span after the tail | First output diff |
|--------|-------------------------------------------|-------------------|
| tape_slices | 385031 (a slice) | 385041 |
| tape_glitch | 265383 (a gesture) | 265392 |
| tape_beat | (50 % speed from the disarm: the tail overtakes the read head, and `tape_window`'s writing-and-s≠1 branch applies at once) | 180008 |

- The 9–10 frames between the read and the first output diff are the half-band interpolator's delay.

So the cause is A alone (the tail), as predicted. Only the frame bracket was wrong: it assumed the read head would
hear the tail at once, which holds only off 100 % speed. B moves no golden, as predicted.

The goldens were regenerated with `GOLDEN_UPDATE=1 REASON="06-06 punch fade: the disarm at 180007 writes a 32-sample
tail (line positions 4615-4643 only); first diff at the tail span's next read"`. tests/golden/README.md records each
change. Carlos approves the hashes at the checkpoint.

## test_punch (tests/test_tape.c)

Before the core change, on the old tape.c: 6 checks failed. The model's worst miss was 1172 LSB, and the 2nd
difference was 0.07965. After the change: 408 checks, 0 failed.

The model (`pn_check`):
- every written position must match `old + pw × (h × SCALE × input + old × (dub − 1))`, or the old expression when
  pw = 1, within 1 LSB (worst found: 0);
- h comes from a reference decimator run over every frame;
- every position the model leaves unwritten must be bit for bit the snapshot.

Cases:
- **Punch in at position 3500 and out at 8000** (dub 50 / input 50): the 2nd difference over the punches is
  **0.00415**, under 0.01112 (06-05 had 0.0576 in, 0.0016 out).
- **Block sizes 1, 7, 64 and 4096** against 256: line and output identical (AC-03).
- **dub 100 / input 0:** the line is bit for bit through both punches.
- **Re-arm 16 samples into the tail:** pw rises from 16/32 to 1 over 32, then goes out again at 9000; it matches the
  model.
- **Disarm in FIRST at the first pass's end:** no tail. This is covered by every run, at frame 20000.
- **Panic at the disarm:** no tail. The cut is reported: 2nd difference 0.07965.
- **Stop while armed, restarted disarmed:** no tail. The cut is reported: 2nd difference 0.07965. The first version
  of the core started a tail at the restart, because the disarm reached begin together with play. The fix: a tail
  starts only if the TAPE was playing at the last call (`wasp`).
- **Erase 32 frames into the tail, then armed again:** the new first pass's overdub is exact at pw 1. This covers the
  pw reset at an erase.

## RT review (/rt-safety-reviewer, the core/tape diff)

Call graph: npiq_render → bus_chunk → NPIQ_FAR npiq_tape_begin / npiq_tape_play / npiq_tape_rec. The new code is the
inline tape_pw, tape_pw_reset and tape_pw_to, plus the counters.

- §A: no allocation, lock, I/O, system call or printf. Each new line is a few float or integer operations.
- §B: m = 0 does nothing. Play and rec are paired in bus_chunk: rec runs only after play, and with `!t->line` both
  return. pw_l0 is written by play and read by rec of the same chunk. A variable block was tested at 1 to 4096.
- §C: no new shared word. pw_tgt, pw_step, pw_left, pw_l0 and tail are written only on the audio side (begin, play,
  rec, and tape_erase_now from play). Attach runs before the render. app/ reads none of them.
- §D: pw stays in [0, 1], step = ±(1/32)·p0, so no denormals. B's decimator runs under the same floor flush, once a
  call, as the armed path.

- **RT-01 [S3]** core/tape/tape.c npiq_tape_rec: an erase inside play's loop resets pw_left and tail after rec's
  snapshot (pw_l0) was taken. It is harmless: after an erase len is 0, so no DUB or tail write follows in that chunk,
  and a first pass's writes (W1) are never weighted. Fix: a comment at the snapshot stating the invariant (done).
- S1: 0, S2: 0, S3: 1. No black box. **Verdict: approved with S3.**

## Task 2: R4 re-measured, mutants, cost, checks

**alias-phase6** (/aliasing-auditor; `build/gcc/tape_alias6.txt`), rc 0. The punch rows now fail the run when one is
over the bound (`sys.exit(1)`). P2 stays reported, accepted at 06-05 (1a).

| Row | 06-05 | 06-06 | Bound 0.01112 |
|---|---|---|---|
| punchin (13) | worst 0.0576, median 0.0405 | worst 0.00520, median 0.00514 | pass |
| punchout (1) | 0.0016 | 0.00128 | pass |
| arm (1, the live bus at the arm, reported) | — | 0.00508 | — |
| J1 (173 jumps) | 0 over | 0 over | pass |

The sine's own 2nd difference is 0.00507, so the punch-in is now at the sine's own level.

**Stop or panic while armed (reported, not fixed).** test_punch measures a 2nd difference of 0.07965 at the cut: the
write stops with no fade. A panic is an emergency cut. A stop ends playback, and the step sits in the line at the
stop's position, heard on later passes. A fix would need a tail that runs while the TAPE is stopped. This is put to
Carlos at the checkpoint. It is measured in test_punch rather than tape_tone, as a small departure from the plan's
Task 2 step 6.

**Mutants.**
- mutate_tape.py: 133 of 133 caught, including 9 new punch mutants. The 9 are:
  - no fade;
  - a fade of 8;
  - no tail;
  - the decimator not primed;
  - pw not reset at an erase;
  - a tail after a stop;
  - a re-arm from 0;
  - rec ignoring the chunk's start;
  - the seam ignoring pw.
- The seam mutant first survived. test_punch gained a fade through the loop start, whose seam weight must equal
  1 + pw × (dub − 1) = 0.734375.
- Three older patterns had moved with the code (the seam line, the erase's reset) and were updated.
- "ramps frozen while not writing" became "ramps frozen while stopped": the early return is now taken only when the
  TAPE is stopped. test_ramps gained a stopped check that catches it.
- All 14 scripts: 458 of 458 (06-05: 449; +9 punch mutants in mutate_tape, 124 → 133).

**Cost** (`make cost`, static upper bound; docs/BUDGETS.md "TAPE punch"):
- TAPE 1 147.2 → **1 199.9** (+52.7 ×2).
  - The play loop's costliest half-rate sample goes 860 → 904.
  - The record loop's goes 119 → 136.
  - BEGIN goes 1.7 → 3.0.
- Render ×2: 9 643.1 → 9 695.8 (216 %). KIT + SEQ is unchanged at 3 062.6.
- The plan's "+1.5" estimate counted only the write's own operations. The model also counts the seam branch and the
  faded-write branch on every sample, although they run once a loop and over 32 samples of a fade. No budget line
  moves. The TAPE's cost is decided at M0 (06-05 3a).

**RAM** (app-device, build only):
- sizeof(npiq_tape) 1 888 → 1 908 B on the host (+20: two floats and three counters).
- .app_ram 45 464 B, unchanged.
- Image 249 688 → 250 144 B.
- SRAM free 10 224 → 10 192 B, with 8 192 still kept spare.
- No soft-double routines.

**Checks.** All rc 0: make test gcc and clang (all goldens, with tape_* at their new hashes), app-test, sanitize,
ui-rules, target, app-device, and emu-smoke under `unshare -rn` (screen identical, correlation 1.0000; a hint only).

**Demo** (`make demo-tape`).
- Before: /tmp/claude-1000/s/437136671739/scratchpad/before/.
- After: /tmp/claude-1000/s/437136671739/scratchpad/after/.

| WAV | First differing frame | Frames differing |
|---|---|---|
| tape_stages | 180008 | 835 |
| tape_slices | 385041 | 1288 |
| tape_glitch (with 7a's arm at 12.03 s, a punch-in) | 265392 | 1180 |
| tape_hold | — | bit for bit |

## Checkpoint result (Carlos, 2026-12-26: "1) sim; 2) faz como você recomenda.")

1. The three new goldens are approved: tape_beat c88473b1, tape_slices 81ce2726, tape_glitch 0bad5489.
2. A stop or a panic while armed stays as built: the write is cut with no fade, and the step is reported
   (test_punch, 0.07965). No plan is opened for a tail while the TAPE is stopped.
