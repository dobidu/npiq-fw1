# 03-05 Evidence — KEYS mode and real-time recording

## Skills

| Skill | Loaded | Use |
|---|---|---|
| /dsp-implementer | yes, before Task 1 | C99 adaptation: static memory, no libc/libm, exact integer derivation (clock span split q = DEN / inc, r = DEN % inc), tests first (oracle, block independence, no-note bit equality) |
| /rt-safety-reviewer | yes, before Task 1 | report below, on the Task 1 core/ diff |

## Task 1 — core/

### Derivation (npiq_seq_where)

A tick falls at a fixed sample from now:
- tick `A + j` falls `floor((u − 1 + j·DEN) / inc)` samples from now, where `A` is the clock's next tick;
- the same formula holds for past ticks, so tick `A − j` fell `ceil((j·DEN − (u − 1)) / inc)` samples ago.

To keep 32 bits for j ≤ 384, write `j·DEN = j·q·inc + j·r`, with `q = DEN / inc` and `r = DEN % inc`. Then
`j·r < 384 × 510 000 < 2^28`, which a static assert checks.

The grids are `next_grid − k·tps`. With `D = next_grid − A`:
- the next grid is `A + (D mod tps)`;
- the previous grid is `tps − (D mod tps)` ticks before `A`, and exists only if `steps_done > D / tps`;
- `pos = (pos_run − D / tps) mod len`.

The nearer grid wins, and a tie goes to the later step.

### Results

| Check | Result |
|---|---|
| test_clock_span | samples_ahead / samples_since = 64-bit oracle for j 0..384, 7 tempi, 400 points each; samples_to unchanged ≤ 340 |
| test_where | **48 000 stamps = tick oracle** (31 214 late, 16 779 early, 7 on the grid), 1 000 cases, 6 divisions, 20–300 BPM, random lengths 1–64 and call sizes; all within ±half |
| test_where_exact | start → pos 0 dev 0; on step 7's grid (1/4, len 5) → pos 2 dev 0; one sample later dev 1 |
| test_live_equals_step | live closed hat on step 1's grid = sequenced closed hat, bit for bit, incl. the open hat's choke, blocks 1 7 64 256 1000 random; stamp pos 1 dev 0 len 16 div 1/16 half exact |
| test_live_none | no note: engine = reference (demo, 40 000 frames, random blocks), live_hits 0, no stamp |
| test_live_order | push order kept; the per-voice rule stops the take (kick, T2, kick, snare → 1 then 3); 16 queued, the 17th refused (note_full 1); 8 a call; stamps lost when not read: the oldest 16 kept, 8 lost |
| test_live_transport_panic_ball | note in the starting call → pos 0 dev 0; in the stopping call → not playing; notes before a panic dropped (silence); a live kick ends its RICOCHET ball (0 events after vs 8 without) |
| goldens | d065e8d6, 8f882216 unchanged (gcc, clang) |
| make sanitize | rc 0 |
| make target | JieLi clang 4.0.1, no warnings; sizeof(npiq_engine) 13 000 B target (was 12 392; +608: two rings 128 + 320 B, indices, counters) |
| make app-device | built, **not installed**; app RAM code 18 172 B in 30 functions (was 17 304 / 26), all 30 call only RAM code; image 107 300 B |

### Cost (AC-6) — stopped for Carlos, decided

| Live notes a call | × 2 estimate | Lines |
|---|---|---|
| 0 (before) | 2 967.4 | 2 980 |
| 1 (kick / closed hat) | 2 976.9 / 2 981.7 | 2 980 → over with the closed hat |
| 2 | 2 985.6 – 2 990.4 | over |
| 8 (one a voice) | **3 042.6** | over by 62.6 |

APPLY stopped and put the options to Carlos.
- **First proposal:** + 32 on the KIT line from the reserve. That was wrong: it halved the need, as if the × 2 also
  applied to the lines. It was caught by `make cost` before anything was committed with it, and re-asked.
- **Decision (Carlos, 2026-12-13):** 8 a call, so a chord plays together. KIT 2 640 → **2 703** (+ 63), reserve
  490 → **427** (8.7 %).
- **Result:** `make cost` gives 3 042.6 of 3 043 lines: within. The reserve floor in test_core moved from 10 % to
  8.5 %, citing the decision. docs/BUDGETS.md updated; the budget doc check has 35 rows.

### RT review (rt-safety-reviewer procedure, on the core/ diff)

**Entry point:** `npiq_render`, in instrument mode, in the DMA half-buffer interrupt.

**New call graph:**
- `take_notes` (inline), which calls `npiq_seq_where`, `npiq_clock_samples_ahead`, `npiq_clock_samples_since` and
  `npiq_seq_cut_ball`;
- `instrument_chunk`, which now also handles the live events in `ev[0..nlive)`;
- `take_panic`, which now also drops the note queue.

```
RT-01 [S2] core/seq/seq.c npiq_seq_where, npiq_seq_cut_ball; core/clock/clock.c samples_ahead/since — called from the
  render without NPIQ_HOT: they would run from flash (XIP) inside the audio interrupt, stalling on a flash busy with a
  store write.
  Rule: 20 §A (no blocking / no flash in the callback); HANDOFF §4 (audio thread: no flash).
  Fix: NPIQ_HOT on all four — DONE; app-device: 30 RAM functions, all calling only RAM code.
RT-02 [S3] core/engine.c take_notes — trusts nothing the UI wrote: track & 3, inst & 7, vel clamped, at most 16 entries
  walked whatever head/tail say. Overflow policies: notes full → push -1 (UI side, counted), stamps full → counted lost
  (the note still sounds).
  Rule: 20 §C (SPSC FIFO with an overflow policy). No change needed.
RT-03 [S3] core/engine.c take_notes — up to 8 npiq_seq_where calls a block, each with 6 integer divisions; counted by
  make cost (take_notes bound 8). No change needed.
```

| Section | Finding |
|---|---|
| A | no allocation, lock, wait, I/O or libc (the event copy became a memmove; fixed by writing the live hits straight into `ev[]`; check_core_symbols passes) |
| B | n = 0 returns before any take; block size independence holds (notes are taken only at a call start) |
| C | every shared word is volatile, 32-bit, single-writer; entry before index (NPIQ_BARRIER) both ways; the panic's drop writes only `note_tail` (the render's) |
| D | integer only; no float, no 64-bit multiply (app-device check "no 64-bit multiply inlined" ok) |

**Totals:** S1 0, S2 1 (fixed), S3 2. **Black boxes:** none (all source in core/). **Verdict: approved with S3.**

## Task 2 — KEYS model and the RECORD edit (app/npiq/keys.c, steps.c)

| Check | Result |
|---|---|
| `tests/test_keys.c` | 457 checks, 0 failed (gcc, clang, sanitizers) |
| key map (AC-3) | KIT: every key at once → 8 notes, white keys 1–8 = instruments 0–7, in key order, ids 0–7; TRACKS 1–3: F3 = 53 + key, octave −2 (F1 = 29) .. +2 clamped; SEL + OP2 → focus 1, no note; a key held across a mode change plays nothing |
| REC (AC-4) | 299 ms tap arms; 300 ms hold does not toggle; REC + a key (pressed during, or already down) does not toggle and the key plays nothing; a tap across the ms counter's wrap arms |
| RECORD rules (AC-5) | on the grid → on, no lock, velocity 100, chance 100 %; DRAG +10 ms → a grid note needs −100 (−10 ms); overdub keeps the snare and RICOCHET flag, the lock is the kick's (+100); TRACK 1 note set, replaced by an overdub; 17th lock → `full`, the step on; length changed, divisor changed, pos ≥ len → 3 refused, nothing written; a 33rd queued edit refused |
| nearest lock | 300 random (div, BPM, DRAG, dev): the recorded lock's sound equals a brute-force search over ±40 000 tenths of ms in every case (ties to the smaller \|lock\|) |
| record → replay (AC-5) | 200 trials on the engine (random BPM 20–300, div, length, TRACK and instrument DRAG; every 10th a 1-step loop at 300 BPM, 1/32): the first time the step plays after the edit is live, its DEVIATION is within **2 samples** of the stamp's (bound 3); 200 of 200 ran; no other step changed |
| preview = apply | the 03-04 property (1 000 random sequences) now includes RECORD ops, some for a TRACK that changed: equal |

The lock search: `c = clamp(live_ms10(dev − drag), lo, hi)`, then c ± 3 tenths (one tenth of a ms is 4.41 samples, so
the nearest lies within a tenth or two of c) under the sequencer's own clamp `clamp(drag + samples(l), ±half)`. The
reach is LOCK_ADD's (`reach_half`, one function for both), with the stamp's half step.

## Task 3 — the app, the simulator, the demo

| Check | Result |
|---|---|
| `keys.txt` (simulator) | all expectations met: 8 KIT notes live while stopped (8 hits, 8 stamps, nothing recorded); keys 9, 16, a black key: nothing; SEL + OP2 → FM, a note there stamped, no KIT hit; octave −2..+2; REC tap arms, 400 ms hold and REC + key do not; armed while stopped: nothing recorded |
| recording in the simulator | a clap played at 124 BPM: step 6, 2 283 samples late (51.8 ms); `rec_lock` = `rec_want` = 517 (51.7 ms); a loop later its DEVIATION is **2 samples** from the live note's |
| overdub | both toms in one block: step 9, KIT bits 100 (hat + low tom + high tom), lock −10 (the last hit's) |
| TRACK changed | KNOB 3 turned between the render taking the note and the handover (length 16 → 17): refused (`rec_refused 1`), nothing written |
| 17th lock | length 32, 24 notes about a step apart: 2 + 14 new locks = 16, 10 refused (`full 10`), recorded 27; `lost 0`, `notes_full 0`, `dropped 0` |
| `check_app_sim.py keys` | red only in the rec pictogram's box (x 70–82, status band) while armed (armed.png, recorded.png), none in keys_leds.png / disarmed.png; step 6's dots at the reach (rows 15..19 below the ZERO-LINE), step 5's hat at −8 ms (rows −9..−3); the leds lines |
| frame period (simulator) | 630 frames in 10 040 ms: **15.9 ms** a frame; keys and stamps every 1 ms (`app_input_only`) |
| latency (simulator) | key read ≤ 1 ms + next block start ≤ 256 frames (5.8 ms): **≤ 6.8 ms** key to sound. Device: 03-07 [M0] |
| make test / sanitize / target / cost | rc 0 / rc 0 / sizeof(npiq_engine) 13 000 B (unchanged since Task 1) / 3 042.6 of 3 043 lines (unchanged) |
| make app-device (NOT installed) | built; RAM code 18 172 B, 30 functions, all calling RAM code (unchanged); image 109 372 B (was 107 300); SRAM free 377 080 B |
| goldens | d065e8d6, 8f882216 unchanged; `git diff ui/`: only the new "oct" string |

RAM added in the app: `steps_op` 8 → 20 B (`steps_state` 280 → 672 B), `keys_state` 32 B, the last stamp 20 B, one
counter; 16 notes (128 B) on `input()`'s stack.

## Negative checks (mutations, each restored after)

| Mutation | Caught by |
|---|---|
| take order: a waiting note's successor taken (tail skips one) | test_engine test_live_order: "call 2: hits 2 tail 4", "stamps out of order" |
| per-voice limit off | test_engine test_live_order: "call 1: hits 3 tail 4" |
| samples_since off by one (`u` for `u − 1`) | test_seq test_clock_span "3956 of 2104440 span checks wrong", test_where |
| samples_since floor for ceil | test_seq test_clock_span "774047 of 2104440", test_where |
| tie rule flipped (`sp <= dn`) | test_seq test_where: "5 of 48000 stamps differ from the oracle" |
| stamp's half from apply-time tempo | test_keys test_record_replay: "trial 0: the replay is 339 samples from the live note" |
| len/div check removed | test_keys test_record_rules: "refused 1" (want 3) |
| REC tap threshold 300 → 500 ms | test_keys test_rec: "a 300 ms hold toggled", "REC + key toggled" |
| live CHAT without choke | test_engine test_live_equals_step: "the live closed hat differs from the step's at sample 5515" |

An equivalent mutant, recorded: `(x + inc) / inc` for the ceiling `(x + inc − 1) / inc` survived. With the clock's
`u − 1` offset, x is never a multiple of inc: the two never differ over 340 M reachable clock states (every sample of
200 000 at 20, 60, 120, 124, 300 BPM, every j ≤ 384). It was replaced by the two mutations above.

## Deviations

| # | What | Why |
|---|---|---|
| D1 | `steps_op` grew to 20 B (note, len, div, dev, half) | the RECORD edit carries the stamp; the plan left the encoding open |
| D2 | `steps.txt` (03-04) edited: REC's hold made 350 ms (a 100 ms "hold" is now a tap), the REC tap arms and a second tap disarms, KEYS' check is `ledbright 0` (KEYS lights its keys now); `check_app_sim.py steps` expects white keys 1–8 dim in KEYS | 03-05 gives REC's tap and KEYS' lights their meaning (AC-3, AC-4); the plan's "do not change 03-04 scripts' expectations" could not hold for these three lines. Every other 03-04 expectation unchanged |
| D3 | The "note on the grid (no lock)" case is proven in `test_keys.c` (exact), not in `keys.txt` | in the simulator a key lands on a millisecond and a block start; an exact grid hit cannot be scripted. The simulator's overdub landed 44 samples early (lock −1 ms) |
| D4 | The length-change refusal in `keys.txt` is timed (`wait 5`) so the render's block falls between the press and the turn | the only order in which the refusal can happen; deterministic in the simulator |
| D5 | The octave shows in KNOB 3's column (unit "oct", new string in `ui/strings.h`) | no "oct" string existed (plan: add it) |
| D6 | REC's tap arms in STEPS too (nothing records there) | one meaning for the button; the plan did not restrict it |
