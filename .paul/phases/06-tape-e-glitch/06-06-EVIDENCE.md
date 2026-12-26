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
