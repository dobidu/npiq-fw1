# 06-03 EVIDENCE: the glitch LAYER

Plan: `.paul/phases/06-tape-e-glitch/06-03-PLAN.md` (b2725cc, audited 97b63c0). Skills: /dsp-implementer and
/rt-safety-reviewer (Task 1), /aliasing-auditor (Task 2). Nothing was installed on the FM-1: `make app-device` only
builds.

## Runs (all rc=0)

| run | result |
|---|---|
| `make test` (gcc and clang) | rc=0. `test_tape` 384 checks, 0 failed, on both compilers. 30 audio golden lines ok (15 × 2 compilers; `tape_glitch` is new). 30 UI scenes ok |
| `make app-test` | rc=0. `tape` includes the ARP scenario (below) |
| `make sanitize` | rc=0 |
| `make ui-rules` | rc=0. No new UI string |
| `make target` | rc=0. `sizeof(npiq_engine)` is 24 532 (unchanged) |
| `make app-device` (built, NOT installed) | rc=0. `.app_ram` 45 464 B of 45 568 (unchanged). Image 246 136 B (was 244 412). SRAM free 10 544 B (was 10 672; 8 192 kept spare) |
| `make cost` | rc=0. KIT + SEQ 3 062.6 of 3 063 (unchanged). TAPE reported (below) |
| mutation (all 13 scripts) | 433 of 433 caught. `mutate_tape.py` 124 of 124 (23 new glitch mutants; 6 older anchors re-anchored, below) |
| `make demo-tape` | rc=0. `tape_glitch.wav`: 9 takes, 0 skipped, 0 late, 60 window wraps, 0 clamps |
| `unshare -rn make emu-smoke` | pass (a hint only). Screen identical to ref_demo.png; audio correlation 1.0000 with host_instrument.wav |

## Goldens: prediction and actual

Prediction (AC-5, committed with the plan): every older audio golden stays bit for bit, `tape_beat` and
`tape_slices` included, and the 30 UI scenes stay unchanged. No older scenario writes the word.

Actual:
- All 14 older audio goldens are bit for bit on gcc and clang, at every block size each check runs.
- The 30 UI scenes are unchanged.
- New: `tests/golden/tape_glitch.sha256` (aac30ed1…, `host/render --instrument --tape-glitch --seconds 14`).
  - It is checked at blocks 1, 7, 64, 128, 256, 1000 and random, with gcc = clang.
  - It was created with `make golden-tape-glitch` (a new file, no GOLDEN_UPDATE).
  - Every word change is on an even frame (S1), and a call ends at each one. A typedef in `host/render.c` checks
    this at compile time.

## Acceptance criteria

- **AC-1** satisfied. Tests:
  - `test_glitch_freeze`: a window of 1 024 from the flow head's integer position; period 1 024 at 100 %; level
    127/127.
  - `test_glitch_repeat`: windows 300 and 5 000. The clamp holds at both ends (20 000 → the whole loop, 10 → 2 ×
    XF), forward and reversed; the wrap count matches.
  - `test_glitch_keys`: a fresh press re-takes; the same word held changes nothing; mode 3 plays as repeat.
  - `test_glitch_return`: 2nd difference 0.00458 against 06-01's bound 0.01112 (the run without the gesture:
    0.00495), across entry, 35 wraps, a re-take and the release.
  - `test_glitch_split`: block independence. Golden at every block size.
- **AC-2** satisfied. Tests:
  - `test_glitch_keys`: reverse negates and half gives 1 − p/254; they stack; a change of speed alone does not jump.
  - `test_glitch_return`: after the release, the flow head equals the no-gesture run's, sample and fraction,
    slices and loop starts included. The old head keeps the gesture's direction through the release crossfade.
  - `test_glitch_flow`: G2, a loop start and a slice during a gesture move the flow head only.
  - With no gesture ever, every older golden is bit for bit.
- **AC-3** satisfied. Tests:
  - `test_glitch_skips`: empty, stopped or erased skips are counted once a press. A stop, a panic or an erase ends
    the gesture, and the held press is not taken again (G4).
  - `test_glitch_rec`: overdubbing while frozen, the write head steps one sample at a time. Every output is
    finite. Blocks 256, 7 and random give the same output (G3).
- **AC-4** satisfied. `app/npiq/tests/tape.txt` covers the ARP scenario:
  - a tap does nothing;
  - key 1 freezes; key 3 wins with repeat 1/8 (window 5 337, below); releasing key 3 gives key 1 back as a fresh
    take;
  - 7 and 8 stack with no jump; a black key does nothing; key 2 with 7 and 8 gives repeat 1/4 (10 674), reversed,
    at half speed;
  - the ARP release with keys held returns to the flow, and those keys play nothing;
  - 7 alone reverses the TAPE;
  - one LAYER at a time: FX tapped in ARP's LAYER does nothing (no SIGNAL screen); ARP is ignored while FX or SEL
    holds; REC in ARP's LAYER does nothing;
  - the empty TAPE skips (`tape_glitch_skips` 1);
  - LEDs: the 8 keys dim (255), the held ones strong (1, 5, 193), ARP lit;
  - no slice plays during any of it (`tape_slice_last` stays 6).
- **AC-5** satisfied. Goldens above. `sizeof(npiq_engine)` unchanged. `.app_ram` unchanged. KIT + SEQ 3 062.6. Cost,
  RT review and mutants below.

**The window at the boot tempo (S4), by hand:** Fs = 24 MHz / 544 = 44 117.647 Hz and the half rate is 22 058.82 Hz.
At 124 bpm a quarter note is 60 / 124 = 0.48387 s. That is 22 058.82 × 0.48387 = 10 673.62 half-rate samples, which
rounds to 10 674. An eighth is 10 674 >> 1 = **5 337**. tape.txt reads `tape_glitch_win 5337` and `10674`. The app
computes it in 32 bits as 2 250 000 000 / (17 × bpm100), rounded. That equals Fs/2 × 60 / bpm exactly; a typedef
checks it. The target has no 64-bit division (`__udivdi3`; the first `make app-device` failed on it).

## Cost (`make cost`; docs/BUDGETS.md "TAPE glitch")

| | before (06-02) | after | change |
|---|---|---|---|
| TAPE (`NPIQ_CYC_TAPE` 100, reported) | 1 022.4 | 1 147.2 | +124.8 |
| play loop, costliest half-rate sample | 831 | 860 | +29 |
| `tape_glitch_step` every half-rate sample (GSTEP) | — | 85.0 | +85.0 |
| events (a gesture word added) | 4.4 | 6.0 | +1.6 |
| KIT + SEQ (line 3 063) | 3 062.6 | 3 062.6 | 0 |
| whole render x2 (4 496, reported) | 9 518.2 | 9 643.1 | +124.9 |

S2: with the gesture's step inline, its branches made a backward jump. `tape_part`'s classifier counted it as a
third inner loop and `make cost` failed ("3 event scans and 2 other inner loops"). The step moved out of line
(NOINLINE `tape_glitch_step`) and is counted on purpose as GSTEP. The classifier's expected counts (3 event scans,
1 clearing) did not change. `render_cost.py` lists `tape_glitch` among the events and zeroes `tape_glitch_step` in
the play map, so it is not counted twice.

## The dropout under the write head (AC-3, measured)

`test_glitch_rec` freezes while overdubbing at 8 phases against the write head, at 141 % and 50 %, and watches the
gain (gate × windows) every half-rate sample. The gain stays under ½ for at most **568 half-rate samples in a row
(25.7 ms)**: 5 606 of 288 000 samples in all. The bound in the test is FREEZE + XF (1 056). At 100 % the frozen
window keeps its distance from the write head, which moves at the same speed, so nothing fades: 0 of 48 000.

## RT review (/rt-safety-reviewer)

Entry: `npiq_render` → `bus_chunk` → `NPIQ_FAR(npiq_tape_play)` and `npiq_tape_begin`. UI side:
`npiq_glitch_push`.
- **A (forbidden):** `tape_glitch`, `tape_glitch_end`, `tape_glitch_step` and the word take in `npiq_tape_begin`
  have no allocation, lock, I/O, printf, flash or libc. They are constant time: no loop, and no divide outside the
  float p/254 and p/127. Per sample, the gesture adds the take test, `tape_glitch_step` (one `tape_move`, one
  `tape_dist`, one compare) and the moves s × gk and s × ok. All functions are in core/tape/tape.c (XIP, reached
  through `NPIQ_FAR`). No black boxes.
- **B (contracts):** any block size. The take is on the first half-rate sample with xf == 0, so a split cannot move
  it (`test_glitch_split`, golden at 1 … random). n = 0 calls change nothing.
- **C (sharing):** `glitch_req` is one aligned volatile word with the UI as its only writer (`npiq_glitch_push`). The
  render reads it once a call. A word overwritten before it is taken is lost (the last wins), never torn. The 4-bit
  press count cannot wrap unseen (≤ 1 change a frame, ≥ 1 take each 5.8 ms). `gack`, `gpend`, `gcur` and `gdead`
  are the render's. The counters are volatile and written only by the render.
- **D (numeric):** gk ∈ {±1, ±(1 − p/254)} with |gk| ≥ 0.5, never subnormal. The sounding gain's target is p/127 or
  1, never subnormal (the slew lands exactly).
- **RT-01 [S3] core/tape/tape.c `tape_glitch`:** mode 3 (unused by the UI) set `glitch_mode` = 4, which reads as the
  reverse bit. Rule: 20 §C, a shared word's every value defined. Fix applied: mode 3 is taken as repeat, both for
  the word and for the comparison with the previous word. Test: `test_glitch_keys` "mode 3 plays as repeat".
- Count: S1 0, S2 0, S3 1 (fixed). Verdict: **approved** (the S3 fixed).

## Aliasing (/aliasing-auditor)

docs/ALIASING.md "Glitch (plan 06-03)" classifies the glitch. There is no new nonlinear path: the wraps are 06-01's
linear crossfade, the level is a linear ramp, and reverse and half are 06-01's reads. There is no new grid. **One
case is outside 06-01's grid:** half speed at a TAPE speed under 50 % reads under 25 % (12.5 % at the slowest), where
the Hermite's images are louder than T2 measured. It is open for the checkpoint; the remedy is T2 (a).

## Mutants (`tests/mutate_tape.py`)

23 new glitch mutants. They cover:
- the window's start, the reverse window and the freeze length;
- the repeat clamp and the wrap crossfade;
- the release target and the flow head stopped;
- half's factor, reverse's sign, the press count and the skip count;
- G4's panic re-take and stop;
- G1's level, slice gain and release gain;
- G2 at the loop start and at a slice;
- G3's window head, G5's glitch and old speeds;
- the take during a crossfade, and `npiq_glitch_push`.

The first run missed 4 (the release target, G3, the old head's speed, the take during a crossfade). The tests now
catch them:
- `test_glitch_return` compares the head right after the release;
- `test_glitch_rec` checks block independence while recording;
- `test_glitch_keys` checks the old head's direction after a reversed release, and holds a word until a slice's
  crossfade ends (`glitch_late`).

Six older patterns stopped matching after the core change, and were re-anchored to the new text with the same
meaning: "restart without a crossfade", "a jump during a crossfade, not held (A2)", "old head frozen", "the odd last
frame dropped (A1)", "the loop start's sample: the event waits (two jumps)" and "a panic keeps a key". All six are
caught. Full results: the Runs table.

## Deviations

1. **The test's seam.** `sl_loop` writes one sample through the loop start, so the test loop has a step at 0 | 1
   that the flow crosses with or without a gesture (the first `test_glitch_return` saw 0.06881 in both runs).
   The test now sets `seam = 1` (the loop is not continuous there) and takes as its bound the larger of 06-01's bound
   and the no-gesture run's own value. Measured: 0.00458, no-gesture 0.00495, bound 0.01112.
2. **Wrong expectations fixed in the tests, not the code:**
   - `test_glitch_split`: 5 takes, not ≥ 6. Repeat 3 → 4 → 5 with reverse is a speed change only.
   - `test_glitch_skips`: the erased case counts 1, not 2. `sl_loop` re-attaches and zeroes the counters.
   - `test_glitch_flow` uses a half-only word, because a window's wraps move the old head.
   - `test_glitch_keys` steps XF + 1 samples, because a wrap's crossfade may delay a take.
   - The repeat test's wrap-count formula underflowed.
3. **The window clamp at `len`.** The whole loop is a window that never wraps (`tape_dist` < len). The special case
   `gn = 0` was removed. The window 20 000 > len is tested.
4. **One LAYER at a time (S3)** is built between ARP and the others: ARP is ignored while FX, REC or SEL is held, and
   FX and REC are ignored while ARP is held. FX with REC, or FX with SEL, behave as before 06-03 (not changed here).
5. **`render.c --tape-glitch`** disarms the TAPE at `NPIQ_TAPE_SLICES_ON` (4.08 s) with no pattern edit: the loop is
   fixed at 100 %. `--tape-glitch-armed` is used for the demo WAV only. It arms the TAPE during the last gesture
   (7a), and its output differs from the golden's from frame 536 211 on (armed at 530 870).

## For the checkpoint

1. Listen to `build/demo-tape/tape_glitch.wav`:
   - 0–4.08 s: the first pass and an overdub.
   - 4.53 s: freeze (1 s).
   - 6.03–8.53 s: repeat 1/4 → 1/64, a fresh press each half second.
   - 9.03 s: reverse (1 s).
   - 10.53 s: half speed (1 s).
   - 12.03 s: repeat 1/16 reversed, with the TAPE armed (7a: printed into the loop, heard on the passes after).
   - The flow between them.
   
   Listen for clicks at entry, wraps and release, and for whether the loop comes back in time.
2. Half speed under a TAPE speed of 50 % is outside the aliasing grid (above). Is that acceptable as heard, or should
   it go to the six-point interpolator (T2 (a))?
3. The dropout while frozen and overdubbing at speeds other than 100 %: up to 26 ms under half gain (above).
   Acceptable?
4. Cost: TAPE 1 022.4 → 1 147.2, reported, not a gate. RAM: `.app_ram` unchanged; SRAM free 10 544 B.
5. Confirm deviation 4 (the LAYER exclusivity as built).

## Checkpoint result (2026-12-25)

Carlos: "aprovado, pode seguir".
1. `tape_glitch.wav` approved as heard.
2. Half speed under a TAPE speed of 50 %: accepted as heard; T2 (a) not applied. The case stays noted in
   docs/ALIASING.md.
3. The dropout while frozen and overdubbing (up to 26 ms under half gain): accepted.
4. Cost and RAM: noted for M0; no line moves.
5. Deviation 4 (one LAYER at a time, as built): confirmed.
