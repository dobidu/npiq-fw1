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
