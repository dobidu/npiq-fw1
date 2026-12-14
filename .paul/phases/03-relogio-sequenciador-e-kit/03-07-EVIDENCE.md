# 03-07 EVIDENCE — TIME page 2, the RICOCHET figure

Skills loaded before Task 1: /dsp-implementer (adapted to C99), /rt-safety-reviewer (report below).

## Task 1 — core/ shares the ball's gaps and reports the last bounce (AC-1)

### What changed

| Where | Change |
|---|---|
| `core/seq/seq.c` | `ball_hit`'s gap loop moved into inline `rico_gaps_fill(grav, bounce, count, gap)` and `rico_gaps_order(dir, gap, n)`, and the keep16 expression into `rico_keep16(decay)`. `ball_hit` calls them, keeping its early return between the two. Exported `npiq_rico_gaps(r, gap)` (clamps, fill, order) and `npiq_rico_keep16(decay)` (clamps) call the same helpers: one copy of the rule |
| `core/seq/seq.h` | declarations, with the onset formula |
| `core/engine.h` / `.c` | `volatile uint8_t rico_k[NPIQ_VOICES + 1]`, `NPIQ_RICO_K_NONE` 0xFF. Set to NONE at init and at the transport's start; written with `ev->bounce` in the event loop (voice = KIT instrument, or 8 + track − 1); a live KIT note sets 0 |
| `tests/test_seq.c` | `test_rico_gaps`: 2 000 random settings against the sequencer (onsets exact, velocities, count), the two extremes, early-rest and inverted coverage; every grav × bounce × count × dir (304 000) against an oracle written from docs/SEQ.md, with 2 452 gaps at the 2 ms edge; clamping; keep16 values |
| `tests/test_engine.c` | `test_rico_k`: NONE at init; 0 after the hit; 1..8 in order; other voices untouched; 2 mid-ball, then 0 after a live kick; stopped unchanged; a stale value cleared at start |
| docs | SEQ.md (proof row, API), CORE.md (`rico_k`), BUDGETS.md ("The gap rule shared (03-07)") |

### D1 — the optimiser's layout and the cost map

The audit asked for `SEQ_LOOP_TRIPS` to be re-derived after the move. The first two versions changed the merge's layout:

| Version | Layout | Model, × 2 |
|---|---|---|
| 03-06 | `@12` (380) ⊃ `@45` (121) ⊃ `@495` (13); `ball_hit` inside `@12` | 230.3 |
| helper by pointer | `@12` (122) and `@45` (137) overlapping; `ball_hit` (the `@176` / `@88` loops) in `@34` only | 256.6 |
| two helpers, by pointer | same | 260.5 |
| by value, `rico_keep16` clamping | same | 257.2 |
| **by value, decay clamped once (kept)** | `@12` (381) ⊃ `@45` (121) ⊃ `@495` (13), `ball_hit` inside `@12`; `@176` 11 instructions (was 14) | **226.0** |

The 256–260 figures were an overcount, not a slowdown. `ball_hit` runs only for a step's hit (at most 11 a block), but in
those layouts its code sat in the region bounded `@34`. I kept the source form that gives the 03-06 layout. The 12 loops
and their roles are the same, so `SEQ_LOOP_TRIPS` (`1,4,2,@64,@11,@39,@34,@12,@45,@495,@176,@88`) is unchanged and still
true. Loop table now:

| Loop | Insns 03-06 | Insns 03-07 | Bound |
|---|---|---|---|
| chunk | 945 | 946 | 1 |
| TRACKS | 515 | 516 | 4 |
| steps | 406 | 406 | 2 |
| locks | 10 | 10 | @64 |
| KIT instruments | 216 | 216 | @11 |
| insertion | 23 | 23 | @39 |
| merge, entry and bounce write | 413 | 412 | @34 |
| merge, through a queue event | 380 | 381 | @12 |
| merge, every round | 121 | 121 | @45 |
| ball scan | 13 | 13 | @495 |
| gaps thrown | 14 | 11 | @176 |
| gaps reversed | 5 | 5 | @88 |

A comment at `rico_keep16` and in BUDGETS.md records the sensitivity.

### Checks

| Check | Result |
|---|---|
| `make test` | rc 0; goldens d065e8d6 / 8f882216 on gcc and clang in every block size; `test_rico_gaps`, `test_rico_k` ok; budget doc ok |
| `make sanitize` | rc 0 |
| `make target` | `sizeof(npiq_engine)` 13 064 → 13 076 (+12: `rico_k[12]`) |
| `make cost` | sequencer 226.0 of 240 (was 230.3); render 3 060.5 of 3 063 (was 3 058.9: `rico_k` +1.6) |

### RT review (/rt-safety-reviewer) — entry point `npiq_render`

Call graph touched: `npiq_render` → `take_transport` (11 byte stores at start) → `take_notes` (1 byte store per live KIT note) →
`instrument_chunk`'s event loop (1 byte store per event) → `npiq_seq_block` → `ball_hit` → inline `rico_gaps_fill`,
`rico_gaps_order`, `rico_keep16`. `npiq_rico_gaps` / `npiq_rico_keep16` are called only from the UI, on its own pattern
copy, and touch no shared state.

- A (forbidden): no allocation, lock, I/O, system call or printf. Loops are bounded (count ≤ 16, n/2 ≤ 8, 11 voices).
- B (contracts): n = 0 unchanged; block-size independence proven by the goldens in every block size.
- C (communication): `rico_k` is single bytes, written only by the render (one core: ISR vs main loop) and read by
  the UI; a byte store cannot tear. No ordering is needed: the marker is a display hint, read once a frame (AC-6).
- D (numeric): integer only; `g * rq` < 2^32 (compile-time asserts, unchanged); no division per bounce.

RT-01 [S3] core/engine.c, event loop: the index `NPIQ_KIT_INSTR + ((track − 1) & 3)` could reach 11, one past 11
voices, if an event ever carried track 4. The sequencer never emits that.
  Rule: 20 §A (no out-of-bounds write in the callback, defensive bound).
  Fix (applied): `rico_k[NPIQ_VOICES + 1]`, the 12th byte in what was padding (`sizeof` unchanged by it).

Count: S1 0, S2 0, S3 1 (fixed). No black boxes. **Verdict: approved.**

### Mutations (core)

| # | Mutation | Caught by |
|---|---|---|
| C1 | `npiq_rico_gaps` does not reverse inverted gaps | test_rico_gaps |
| C2 | `npiq_rico_gaps` does not clamp | test_seq aborts (count 255 writes past `gap[16]`): a failed run |
| C3 | `npiq_rico_keep16` does not clamp | test_rico_gaps (keep16(255)) |
| C4 | the rest rule moved one sample (≥ 88 → > 89 × 128) in the shared helper | the documented-rule oracle (2 488 gaps wrong). Survived before that oracle was added: the sequencer and the figure change together, so only an independent oracle sees it |
| C5 | `rico_k` gets bounce − 1 | test_rico_k |
| C6 | a live note does not set `rico_k` | test_rico_k |
| C7 | the start does not reset `rico_k` | test_rico_k |
| C8 | init leaves `rico_k` at 0 | test_rico_k |
