# 06-05 EVIDENCE: phase 6 close

Plan: `.paul/phases/06-tape-e-glitch/06-05-PLAN.md` (52738d8, audited d9812f5).
- Skills loaded: /aliasing-auditor (Task 1) and /rt-safety-reviewer (Task 2).
- /dsp-implementer was not needed: no RT finding is S1 or S2, so core/ is not touched.
- Nothing was installed on the FM-1: `make app-device` only builds.

## Runs

All rc=0.

| run | result |
|---|---|
| `make test` (gcc and clang) | Every audio golden ok on both compilers. tape_beat, tape_slices and tape_glitch are ok at blocks 1, 7, 64, 128, 256, 1000 and random. 34 UI scenes ok. AC-24 status sweep ok. AC-15 wear sweep ok. `test_live` has 89 173 checks, 0 failed (89 168 before: +4 for the scan check, once per length, and +1 for the fill check) |
| `make app-test` | rc=0 |
| `make sanitize` | rc=0 |
| `make ui-rules` | rc=0. No new string |
| `make target` | rc=0 |
| `make cost` | Unchanged: KIT + SEQ 3 062.6; TAPE 1 147.2 (play 860, record 128 a half-rate sample); whole render ×2 9 643.1 (214 %) |
| `make app-device` (built, NOT installed) | `.app_ram` 45 464 B (147 functions). Image 249 688 B. SRAM free 10 224 B. "no soft-double routines"; "no 64-bit multiply inlined beside a load". words: 12 own + 51 common (was 9), new `web/words/212adcb831.json`; the old id's file is kept, since the files are frozen by id |
| `make alias-phase6` | rc=0. Report `build/gcc/tape_alias6.txt`. 8 cases over (P2); J1 all pass |
| `make demo-phase6` | rc=0. `build/demo-phase6/`: 5 WAVs, 4 PNGs ×3, README.txt. `tape_half_slow.wav`: 1 take, 0 skipped |
| `unshare -rn make emu-smoke` | Pass, a hint only. Screen at 1 900 ms identical (0 of 57 600 px). Audio correlation 1.0000 |
| mutation scripts | 449 of 449 (below) |

## Goldens and budgets: prediction and actual

Prediction (AC-6, committed with the plan):
- every audio golden and the 34 UI scenes bit for bit;
- make cost unchanged: KIT + SEQ 3 062.6, TAPE 1 147.2, the render ×2 9 643.1;
- `.app_ram` 45 464 B and SRAM free 10 224 B.

`host/render.c` gains `--tape-glitch-slow`. The file is shared with the goldens, so the plan names the check: make
test after the flag (S4).

Actual: as predicted.
- Every audio golden is bit for bit on gcc and clang, after `--tape-glitch-slow` was added: the flag only switches
  the script and adds an edit when it is given.
- The 34 UI scenes are bit for bit; `ui.sha256` was not touched.
- make cost is the same, number for number.
- `.app_ram` and SRAM free are unchanged.
- No file in core/ changed (`git status`).

## Aliasing (/aliasing-auditor; AC-1, AC-2)

**The grid commit.** e07e3c3, "06-05: the P2 and J1 aliasing grid, committed before any run". It holds only
`tools/alias/tape_aliasing.py`'s header, which is AC-1 word for word plus what AC-1 leaves open:
- the stacked case's signs;
- P2's start, 0.5 s after the take;
- J1's line: −12 dBFS, 1 935 periods in 42 692 half-rate samples;
- J1's spacing and its press script;
- the DUB run's settings and the slice_near landings;
- the spectrum's frames.

These are the deviations written before the run. No measurement preceded e07e3c3. The only earlier run was a smoke run
of `tape_tone jump`, which counted the events (64 slices, 64 wraps, 16 under DUB) and measured nothing.

**Results.** `make alias-phase6`, rc=0, report in `build/gcc/tape_alias6.txt`. alias-tape is unchanged: 10 of 25 over,
the same numbers as docs/ALIASING.md.

| case | result | verdict |
|---|---|---|
| P2, 5 kHz, at 25 / 35 / 50 % and −35 % rev, with half | SAR 26.5 dB; AMAX −26.5 / −26.1 / −26.6 / −26.1 dB at 2 133 / 2 984 / 4 265 / 2 984 Hz | over: T2's image |
| P2, 10 kHz, the same | SAR 3.8 dB; images at 1 508 / 2 111 / 3 016 / 2 111 Hz; A2k −20.3 dBFS at 12.5 % | over: T2's image |
| J1, 64 slices | worst 0.00842 | pass |
| J1, 64 repeat-1/16 wraps | worst 0.00880 | pass |
| J1, 8 entries and 8 releases | worst 0.00510 and 0.00880 | pass |
| J1, 13 loop starts | worst 0.01042 | pass |
| J1, 8 slices under DUB 50 % and 8 slice_near | worst 0.00705 and 0.00509 | pass |
| R4, outside the grid: punch-in mid-loop | 0.0576 at the arm's position, every pass after | over (reported) |

All 173 jumps are under the bound 0.01112. The sine's own 2nd difference is 0.00507.

**What P2 shows.** The image's level re the tone is the same at every speed: 26.5 dB at 5 kHz, 3.8 dB at 10 kHz, as
T2 at 50 %. The speed moves only its frequency, (Fs/2 − f) × v × k. 06-03's note expected the images to be louder
under 25 %. They are not; they are lower in frequency, and only the 10 kHz tone at 12.5 % puts one under 2 kHz. So
1b, the clamp at 25 %, would keep that image above 3 kHz without lowering any image.

**R4 (found by J1's overdub run).** The first run showed a 2nd difference of 0.0669 away from every jump. Traced, with
a debug copy of tape_tone in the scratchpad:
- the read head sat at w + 3, as it should;
- the step was in the line, at the arm's position (15 188), played back each pass;
- a later pass re-recorded it at half level at position 39 985 (0.0207).

The cause is the punch-in:
- `npiq_tape_rec` does not run the decimator while disarmed, so at the arm it resumes from stale state;
- the write switches from old to in × input + old × dub with no fade.

The run had changed dub and input at the arm itself. tape_tone now sets them 256 frames before the arm, so the ramp is
done and the step is the arm's alone: 0.0576. A disarm and one more loop were added to hear the punch-out, 0.0016
here, because the bus re-recorded the same sine.

This is a finding outside the grid. It is not tuned and not fixed here: it is a core change, and the plan builds no
remedy. docs/ALIASING.md R4 has the costed remedy, a 32-sample punch fade and a primed decimator, about +1.5
cycles/frame ×2. It goes to the checkpoint as decision 4. The J1 rows did not move with these changes, except the loop
row, which gained the extra loop's two starts.

## RT review (/rt-safety-reviewer; AC-3, AC-10 for phase 6)

**Entry points and the execution model.** One core.
- The audio thread is the DMA interrupt: `app_render` → `npiq_render` → `bus_chunk`.
- The UI is the main loop (`app_frame` and the key handlers), preempted by the interrupt at any instruction. It
  never preempts the interrupt.
- So the two threads never run at once. The interrupt sees the UI's words as of the instruction it preempted; the UI
  sees the render's words as of its last completed chunk or call.

**The call graph** (from npiq.dis; every TAPE function is XIP, reached through NPIQ_FAR):
- `npiq_render` (RAM) calls `npiq_tape_begin` once a call (engine.c:995). That calls `tape_first_end`,
  `tape_erase_now` and `tape_glitch_end`.
- `bus_chunk` (RAM) calls `npiq_tape_play` and `npiq_tape_rec` once a chunk (engine.c:818, 831).
  - `npiq_tape_play` calls `tape_erase_now`, `tape_glitch`, `tape_glitch_end`, `tape_loop_start`, `tape_slice`,
    `tape_first_end` and `tape_glitch_step`.
  - `npiq_tape_rec` calls nothing.
- The rest is inline in tape.c and halfrate.h: the reads, the Hermite, the half-band up and down, the moves, the
  zone and the windows.
- No call leaves tape.c. app-device reports: "calls out of RAM or through a pointer allowed in bus_chunk,
  cloud_begin, cloud_chunk, npiq_render (ram_code_allow)". The TAPE adds no RAM function, and `.app_ram` is unchanged
  at 45 464 B.

**A. Forbidden in the audio path.** None.
- No allocation, no lock, no wait, no I/O, no printf and no flash anywhere in the graph. core/ links no libc.
- The only loops are bounded: the chunk's m ≤ 256 frames; `tape_due` over the chunk's events; 6 decimator states.
- The line is zeroed only in `npiq_tape_attach`, at init, never in the audio path.
- app-device: "no soft-double routines (single-precision FPU only)"; "no 64-bit multiply inlined beside a load".
  `npiq.dis` has no `__udivdi3`, `__divdi3`, `__umoddi3` or `__moddi3` (grep: 0 lines).

**B. Contracts.**
- **n = 0**: `npiq_render` returns before any TAPE call (engine.c:983). `npiq_tape_play`'s m is 1..256 by
  construction.
- **Block-size independence**: test_tape's test_split and the glitch tests run blocks 1, 7, 64, 256 and random sizes
  (1..700 and 1..1000), bit for bit against 256, line included.
- **In-place**: `tape->out` is the TAPE's own buffer. `npiq_tape_rec` reads `mix` and writes only the line.

**C. Shared words.** Every word is an aligned 32-bit field of `npiq_tape` or `npiq_engine`. The pi32v2 loads and
stores each with one instruction (npiq.dis). One side writes each word.
- **UI → audio** (the audio reads each once a call, in `npiq_tape_begin`):
  - `rec_req`: armed by `npiq_engine_tape_arm` (engine.c:1235); disarmed by `npiq_panic` (engine.c:1143), then
    `NPIQ_BARRIER` before `panic_req`.
  - `erase_req`: a count, read-modify-written by the UI (engine.c:1241).
  - `key_req`: a count, vel and slice, read-modify-written by `npiq_note_push` (engine.c:1037). npiq.dis
    `200c476` loads it as one word and `200c490` stores it as one word.
  - `glitch_req`: one store by `npiq_glitch_push` (engine.c:1046; npiq.dis `200c4a4`, `[r0+r2<<2] = r1`).
  - The take: `t->key_req` and `t->glitch_req` are each read once, into a local (tape.c:169, 188). `rec_req` and
    `erase_req` are read once (tape.c:146, 162). A press between two calls is taken at the next.
  - Order: none is needed between these words. Each is a whole request, and the counts (key, erase, press) make a
    repeat visible. The note queue's own order (data, `NPIQ_BARRIER`, then head; engine.c:1033) is unchanged.
- **Audio → UI**: `len`, `w`, `rd.i`, `fl.i`, `gon`, `gws`, `gn`, `glitch_mode`, `rec`, `firsts` and `erase_ack`,
  plus the counters.
  - `live_tape_fill` reads each once through volatile (live.c:725–738, `v32`). In npiq.dis each is a word load, and
    the int16 line is read with `h[r3++=2] (s)`, one halfword load.
  - `tape_frame` reads `rec` through a volatile cast (app.c:1708).
  - The audio stores the line with `h[r8+r10<<1] = r0` (npiq.dis `200fc32`), one halfword store.
- **The interleavings, each harmless:**
  - *A torn read across two words.* The interrupt can land between `live_tape_fill`'s reads, so `w` can be from one
    chunk and `rd.i` from the next, or `len` from before an erase and `w` from after. Each position is clamped into
    `[0, len)` (`clamp_pos`, live.c:715) before it is drawn, so a mixed set draws a head one chunk off for one frame,
    never outside the loop. No single word can tear: each is one aligned load.
  - *A line sample written between two bucket reads.* `live_tape_scan` reads 32 buckets of the line per call while
    the record may write it. A bucket shows the line as it was at each sample's read: old or new samples, each whole
    (halfword loads and stores). The bucket's peak is then from a mix of the two passes for one scan cycle. That is
    display only, and the next cycle corrects it.
  - *A len change in the middle of a scan.* `len` is read once, at the call's start (live.c:672). A call finishes its
    32 buckets with the old `len`. Every index stays under the old `len` ≤ NPIQ_TAPE_LEN, inside the line's memory.
    The next call sees the new `len`, `firsts` or `erase_ack` and restarts from zero (live.c:684). An erase sets
    `len = 0`, and the scan zeroes the table.
- **The UI's RMW words.** `key_req` and `erase_req` are read-modify-written by the UI, which is safe only with one
  writer. Today every writer runs in the main loop (app.c:1182, 1258, 1290, 1301, 1311; `app_panic` is called from
  the main loop, app.c:837).

**D. Numerics.**
- Every float slew ends in an exact assignment:
  - the gain `g`: `t->g = tgt` (tape.c:670, 674);
  - the slice gain `sg`: on `sg_tgt` when `sg_left` reaches 0 (tape.c:678);
  - the speed's glide: `s = s_tgt − s_step × s_left`, exactly `s_tgt` at 0 (tape.c:602);
  - dub and input: the same form (tape.c:723).
- The crossfade weight is `xf × 1/32` from an integer (tape.c:651). `gk` and `ok` are assigned, never decayed
  (tape.c:344, 105, 367, 410, 454, 518).
- So no slew decays geometrically, and none can reach a subnormal.
- **The IIR states.** The decimator's all-pass states are flushed under 1e-15 once a call while armed (tape.c:765).
  They rest, unrun, while disarmed. The interpolator's are zeroed after 16 zero inputs (tape.c:689). The tap's input
  is held to ±4, with a NaN taken as 0 (tape_san, tape.c:711).
- **No other value can go subnormal.** Every playback product g × sg × v is either exactly 0 or far above FLT_MIN:
  - v is an int16 Hermite over 16 384;
  - g moves in steps of 1/32 or 1/96;
  - sg is vel/127, or a 32-step ramp.

**Findings.**

```
RT-01 [S3] core/engine.c:1037, 1241 — key_req and erase_req are read-modify-write by the UI: one writer assumed
  Rule: 20 §C (single-writer words; an RMW by two producers loses an update). Today every caller is in the main loop.
  Fix (not applied; core/ is out of scope for an S3): keep every TAPE request on the main loop. Phase 7's USB-MIDI
  notes must be queued to the main loop, or key_req must become one word per producer. Recorded for phase 7's plan.
```

S1: 0. S2: 0. S3: 1, listed with its reason (a contract for phase 7; no effect today).
Black boxes: none. Every function in the graph is in tape.c or inline from halfrate.h, read in source and in npiq.dis.

**Verdict: approved with S3.**

## Mutants (AC-4)

`tests/mutate_live_tape.py` has 16 mutants on app/npiq/live.c and live.h:
- the bucket bounds, three ways;
- >> 6;
- the 255 clamp removed;
- a chunk of 33;
- each of the three restart conditions dropped;
- the len-0 zeroing removed;
- clamp_pos removed, and clamp_pos keeping p == len;
- the gesture fields read when gon is 0;
- the settings compared after the store;
- steps unclamped above and below.

The first run caught 14 of 16. Two were missed, "chunk 33" and "clamp_pos keeps p == len", and two checks were added
to test_live (deviation 3). Now 16 of 16 are caught.

All fourteen scripts, run in sequence (nothing built meanwhile; `git status` clean of mutants after):

| script | caught |
|---|---|
| mutate_cloud | 20 / 20 |
| mutate_engine_cloud | 17 / 17 |
| mutate_engine_fm | 18 / 18 |
| mutate_engine_pitch | 20 / 20 |
| mutate_engine_sound | 18 / 18 |
| mutate_fm | 26 / 26 |
| mutate_fx | 43 / 43 |
| mutate_mix | 33 / 33 |
| mutate_mts | 20 / 20 |
| mutate_pump | 35 / 35 |
| mutate_scope | 32 / 32 |
| mutate_tape | 124 / 124 |
| mutate_wear | 27 / 27 |
| **13 older** | **433 / 433** |
| mutate_live_tape (new) | 16 / 16 |
| **all** | **449 / 449** |

## Deviations

1. **R4, outside the grid** (above). J1's overdub run found that a punch-in mid-loop prints an unfaded step. It is
   reported with a costed remedy and put to the checkpoint as decision 4. core/ is not touched.
2. **tape_tone jump after the first run.**
   - It ramps dub and input 256 frames before the arm, so the punch-in step is the arm's alone.
   - It ends with a disarm and one loop more, to hear the punch-out.
   - It marks where the punch positions are read back.

   Only the punch rows and the loop row moved.
3. **tests/test_live.c** (not in the plan's files) gains two checks, because the first mutant run missed two:
   - "chunk 33, not 32": a full scan of 8 calls must end where it began;
   - "clamp_pos keeps p == len": a write head standing at len is drawn at 0.
4. **The J1 window** runs from 64 frames before a jump to 64 after its crossfade, stricter than ±64 around the take.
   The sidebands are each jump's frame against the sine, not the output minus an ideal crossfaded loop. Both are
   written in e07e3c3.

## For the checkpoint

1. **P2**: (a) accept (recommended), or (b) clamp the composed speed at 25 %.
   - The measurement favours (a): the images are T2's, at the same level at any speed.
   - (b) only keeps the 10 kHz image above 3 kHz. It does not lower it, and half at a slow TAPE stops being half.
   - Listen: build/demo-phase6/tape_half_slow.wav, 5.53–7.53 s.
2. **USB input to the TAPE** (HANDOFF §12 #4): (a) phase 7, beside USB-MIDI (recommended), or (b) post-1.0. RT-01
   applies to phase 7 either way.
3. **TAPE cost**, 1 147 % of its line and the render ×2 at 214 %: (a) M0 decides, as for phases 4–5 (recommended), or
   (b) split the play loop's steady path now. If (b), it becomes 06-06.
4. **New: R4, the punch-in.** (a) fix it in a plan of its own, 06-06, before phase 6 closes (recommended): a 32-sample
   punch fade and a primed decimator, about +1.5 cycles/frame ×2, a golden prediction (tape_glitch's 7a arm moves),
   tests and mutants. Or (b) defer it to M0, with the click accepted on the host for now.
   - (a) is recommended because a punch-in is the TAPE's normal gesture (arming while a loop plays), and the step is
     5× the restart bound the other jumps keep.
   - Measured, not in a demo: J1's overdub run (`build/gcc/tape_alias6.txt`, the punchin rows). tape_glitch.wav's
     7a arm at 12.03 s is a punch-in, but its file ends 14 s in, so it barely holds a pass after the arm.

## Checkpoint result (2026-12-26)

Carlos: "todas as recomendadas".
1. **1a**: P2 accepted, as T2 at 06-01: the images keep T2's level at any speed. No clamp; nothing to build.
2. **2a**: the TAPE's USB input goes to phase 7, beside USB-MIDI (ROADMAP phase 7 scope). HANDOFF §12 #4 is cited,
   not edited. RT-01 goes with it: USB-MIDI notes reach the TAPE through the main loop.
3. **3a**: the TAPE's cost stays reported, not gated. M0's calibration decides, as for phases 4–5.
4. **4a**: R4 is fixed in plan 06-06 (the punch fade, the primed decimator, a golden prediction, tests, mutants).
   Phase 6 closes after 06-06, so 06-05's UNIFY makes no phase transition.
