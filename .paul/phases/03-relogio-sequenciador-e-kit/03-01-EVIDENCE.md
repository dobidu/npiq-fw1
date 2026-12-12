# 03-01 Evidence — the clock and the sequencer

All runs on 2026-12-12, WSL2.
- **Device:** nothing touched the FM-1.
- **App:** unchanged. `app/npiq` doesn't include the sequencer yet (03-03).

## Final run

| Command | Exit | Key lines |
|---|---|---|
| `make test` | 0 | test_core 69/0, test_ui 84/0, **test_seq 76/0** on gcc and clang; audio golden `d065e8d6…` unchanged, gcc = clang; ui goldens unchanged; onsets ok; seq_render block independence ok (729 events); app-test ok (png, audio, controls, app.h) |
| `make sanitize` | 0 | 69/0, 84/0, 76/0 on both compilers (ASan + UBSan + float-cast-overflow) |
| `make target` | 0 | core symbols ok (6 objects, now with clock.o and seq.o) |
| `make cost` | 0 | render 206 cycles/frame (unchanged); **sequencer 8 956 cycles/block = 35.0/frame, × 2 = 70 = 58 % of NPIQ_CYC_SEQ** |
| tools/cost unit tests | 0 | 12 tests: per-block nesting, `@N` totals, wrong loop count, a call target on a closing line |

## Acceptance criteria

| AC | Evidence |
|---|---|
| AC-1 clock | `test_clock_exact`: every tick's sample = `ceil(T·DEN/inc)` (64-bit oracle), 10⁶ samples × 11 tempi, 20.00–300.00 BPM. `test_clock_blocks`: identical tick positions in blocks 1/7/64/256/1000/4096/random. `test_clock_tempo_change`: 6 jumps keep the beat phase. Compile-time asserts hold the 32-bit bounds. No float or 64-bit product in clock.c (the target symbol check passes) |
| AC-2 DRAG (AC-04) | `test_drag`: kick on the grid (dev 0), snare at +882 ± 1 samples (20 ms). `test_drag_negative_and_clamp`: −30 ms lands early on all 30 events, none late; −2 000 ms is held at −½ step (−2 757); a negative DRAG on step 0 is placed at 0 and counted late. `test_kit_instruments`: 8 instruments on one step, each with its own DRAG, come out in time order. **Audio:** `check_onsets.py` over 30 s measures 61 kicks at error 0 and 30 snares at +19.992 ms, error 0 |
| AC-2 tempo change | `test_tempo_changes`: 7 jumps between 20 and 300 BPM with JITTER 100 and DRAG ±40 ms; no event lost, doubled or reordered within a TRACK; dropped 0 |
| AC-3 JITTER (AC-05) | fixed seed: loop 2 = loop 1 on 16/16 steps; live: differs; all offsets within ±60 % × ½ step; JITTER 0 → 0; 4 400 live offsets fall evenly in four quarter bins (± 5 %), mean within ±20 samples. Hash avalanche: 15.5–16.5 bits |
| AC-4 polymeter (AC-07) | 16 × 5 meet first at step 80; all six divisors' steps sit exactly on `ceil(k·tps·DEN/inc)` |
| AC-5 | probability 50 %: 900–1 100 of 2 000, repeatable across runs and block sizes; 0 % never; 100 % always (2 000/2 000). A:B 1:2, 2:2, 1:4, 3:4 exact over 40 loops. Fill: none while off, all while on. Locks: 16 accepted, the 17th refused with nothing overwritten, replace and clear work; the time lock moves only its step (+441 samples, −30 000 held at −½ step); the velocity lock applies |
| AC-6 | symbol check and target build pass; the block path is `NPIQ_HOT`, its helpers `NPIQ_INLINE`; cost within budget × 2; audio golden unchanged |
| counter wrap | `test_wrap`: the tick counter crosses 2³² and the sample counter starts 10 000 before 2³²; the events are identical |

## Negative checks

| Change | Result |
|---|---|
| right channel of the onsets WAV moved 2 samples | `check_onsets.py` FAIL, worst 2 samples, exit 1 |
| JITTER hash ignoring the loop (live = fixed) | test_seq: 6 failures (live equals fixed; distribution) |
| total-offset clamp removed | test_seq: the locks test fails (a lock beyond ½ step) |

## RT review (rt-safety-reviewer procedure) of `npiq_seq_block`

**Call graph:** `npiq_clock_set_bpm` and `npiq_clock_advance`, plus inlined helpers: `schedule_track`,
`step_plays`, `locks_of`, `jitter_samples`, `ms10_to_samples`, `npiq_hash3`, `npiq_clock_samples_to`.

| Section | Finding |
|---|---|
| A. Forbidden calls | No allocation, lock, I/O, libc or libm. The init zeroing goes through a volatile pointer, so no `memset` (init only) |
| A. Termination | Every loop is bounded: queue 32, locks 16, instruments 8. The step loop ends at the lookahead bound (j ≤ 340) or the chunk edge, and `next_grid` grows each pass |
| B. Contracts | Any n, including 0, and any block size: proven by the tests. Divisors are never zero (inc ≥ 34 000; `cond_b` checked). Overflow bounds: `r × amp` < 2¹¹ × 2¹⁷; `ms10` clamped to ±40 000 before × 75 |
| C. Shared state | **RT-01 [S3]:** `bpm_pending` and `fill` are single words, but `trk[]` (steps, locks, DRAG…) is written field by field. Once the UI edits it while the render runs (03-03), a half-written lock or step can be read. Fix in 03-03: the UI edits a copy and hands it over at a block start (double buffer or sequence word), as docs/APP.md says |
| D. Numerics | Integer only; no float on this path |

**Verdict:** approved with one S3, open for 03-03.

## Deviations

| # | What | Why |
|---|---|---|
| D1 | A KIT step plays a **mask** of instruments, so several sound at once. The TRACK queue is sorted (32 entries), with order kept per instrument | One instrument per step couldn't put a straight kick and a late snare on the same step, which is the point of per-instrument DRAG |
| D2 | A tempo change keeps the beat phase exactly (`u` unchanged), instead of "rescaled to within 1/64 sample" | `u` turned out to be tempo-independent; the plan's rescale was both wrong (it kept samples, not phase) and unnecessary |
| D3 | Probability always varies with the loop; fixed or live applies to JITTER only | With a fixed seed, probability would choose the same steps forever |
| D4 | Scenarios are built into `host/seq_scenarios.c` instead of files; `tests/check_seq_blocks.sh` added | Shared by the test and the renderer without a parser |
| D5 | Cost tool: a `--per-block` mode with `@N` total bounds; `parse` joins a call target printed on a block's closing line | The frame model doesn't fit block code. The render estimate is unchanged (206). 4 new unit tests |
| D6 | Hash constants from Chris Wellons' "lowbias32" (credited in hash.h and SEQ.md) | Constants, not code; licence list unchanged |
| D7 | AC-1's count formula corrected to `floor((N−1)·inc/DEN) + 1`, and every tick's sample checked | The plan's `floor(N·inc/DEN)` miscounts a tick on the last sample; the per-tick check is stronger |
| D8 | Each instrument's last time is refreshed once a chunk | So that an instrument silent for over 13 h never looks "in the future" after the sample counter wraps |
