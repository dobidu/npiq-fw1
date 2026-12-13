# 03-02 Evidence — the KIT and RICOCHET

All runs on 2026-12-12, WSL2.
- **Device:** nothing touched the FM-1.
- **App:** unchanged. `app/npiq` doesn't render the sequencer or the KIT yet (03-03).

## Final run

| Command | Exit | Key lines |
|---|---|---|
| `make test` | 0 | test_core 69/0, test_ui 84/0, **test_seq 115/0**, **test_kit 26/0** on gcc and clang. Audio golden `d065e8d6…` unchanged; **KIT golden `8f882216…`** equal on gcc and clang; ui goldens unchanged. Onsets ok (drag and rico). Block independence ok: beat 773 events, rico 161 events, KIT audio of beat |
| `make sanitize` | 0 | every test on both compilers (ASan + UBSan + float-cast-overflow) |
| `make target` | 0 | core symbols ok, 7 objects (now with kit.o; deny list now also `memcpy`, `memset`, `memmove`); `sizeof(npiq_event)` = 16 asserted |
| `make cost` | 0 | render 206 cycles/frame (unchanged); **sequencer 27 914 cycles/block = 109.0/frame, × 2 = 218 = 99 % of NPIQ_CYC_SEQ (220)**; **KIT 302 133 cycles/block = 1 180/frame, × 2 = 2 360 = 96 % of NPIQ_CYC_KIT (2 460)** |
| budget doc check | 0 | 35 rows match `core/budget.h` |

## Acceptance criteria

| AC | Evidence |
|---|---|
| AC-1 timing (AC-06) | `test_rico_exact`: every bounce at `t0 + ((cum + 64) >> 7)` against the Q7 formula; I1 for grav 10 = 1 129 412, r_q8 for 95 = 243, tested on their own. On audio, `check_onsets.py --rico` with a Fractions oracle over 20 s: **kick 10 balls × 9 (normal, r 0.6992), worst 0 samples, gaps within 0.578 samples of I1 · rᵏ; snare 10 balls × 7 (inverted, r 0.6016), worst 0 samples, gaps within 0.675 samples**. The inverted order (same n, reversed) is checked in `test_rico_exact`; the min-gap stop (grav 100: at rest after 2 bounces, no gap under 88 samples) in `test_rico_rest_decay_rise`. Tempo: `test_rico_tempo_wrap` — a tempo change mid-ball moves nothing; the counter wrapping gives the same events. Blocks 1/7/64/256/1 000/4 096/random: same events |
| AC-2 intensity, pitch, voices | `test_rico_rest_decay_rise`: velocity non-increasing and strictly lower with decay > 0, in both directions; bounce k carries k · rise cents; `npiq_kit_trigger` applies them. `test_rico_cut`: kick + snare on one step, each with its own settings; a plain kick pulled −60 ms by a time lock cuts the kick's ball (0 bounces at or after it) and leaves the snare's 16. **`test_rico_cut_keeps`** (added in APPLY): the 9 bounces before a cutting hit all sound in every block size. No queue room taken: `dropped` 0 in every scenario |
| AC-2b safe settings | `test_rico_settings_safe`: every RICOCHET field swept over its extremes, past the setter too (the render clamps again): no zero gap, no overflow, `dropped` 0. Static asserts bound the gap sum. `test_settings_safe` (KIT): tune ±10 000, decay 0 and 65 535, every field at its extremes, retriggers: no NaN or Inf, peak ≤ 0.9 |
| AC-3 the KIT | `test_kit.c`, values printed: kick **171 → 50 Hz (×3.42)**; snare tonal peak **183 Hz, 24.7 dB** above the floor, **48 %** above 2 kHz; hats **100 %** above 5 kHz; clap **3 bursts** 6 dB apart in 40 ms; click **−131.9 dB** at 10 ms; toms **92 / 148 Hz (×1.61)**; exp2 worst **0.0056 cent** over ±2 400; velocity 64 → **0.2539** (want 0.2540); +1 200 cents → **×1.998**. Silence: all idle after 4.1 s, output exactly 0, filter states 0. **No subnormals** in blocks of 1, 256 and 1 000 (RT-02). Choke and same-sample rule in docs/KIT.md; retrigger worst **×1.26** (deviation 1). Headroom: 108 cases, all 8 at 127 on one sample: **peak 0.729**, ceilings sum 0.90 |
| AC-4 golden | `tests/golden/kit_beat.sha256` = `8f882216…`: gcc = clang, and the same in blocks 1/7/256/1 000/4 096/random (`check_seq_blocks.sh`). `make test` only compares; `make golden-kit` refuses without `GOLDEN_UPDATE=1 REASON=…`. Pinned once, at creation (30bd3a5); every later change in this plan kept it. `test_silence`: no events → exact zeros; n = 0 writes nothing |
| AC-5 RT, cost, RAM | RT review below: approved with S3. Render-path functions `NPIQ_HOT`, helpers `NPIQ_INLINE`; no 64-bit multiply (no `mul64` in either estimate). Cost: lines moved with Carlos's approval (deviation 2), both within × 2. **RAM on the target: `npiq_seq` 5 812 B + `npiq_kit` 928 B = 6 740 B of NPIQ_RAM_ENGINE_MAX (24 576), 27 %.** Code: `kit.o` 11 092 B, `seq.o` 3 640 B of `.text` |
| AC-6 Carlos listens | pending: the checkpoint below |

## Negative checks

Each mutation must make a check fail; the source was restored from git after each.

| Mutation | Caught by |
|---|---|
| wrong r in the oracle (`r_q8 + 1`) | `check_onsets.py --rico` fails: kick worst 287 samples, gaps 51.2 samples off; snare 67 / 16.9 |
| velocity rises each bounce (`keep16 = 100 + decay`) | `test_rico_rest_decay_rise` fails (16 of 17 wrong); `check_onsets.py --rico` fails (kick: 11 onsets, want 91) |
| the cut decided when the hit is queued, not emitted | **at first nothing failed**: the tests only proved the bounces after the hit were gone. Added `test_rico_cut_keeps` (05c01d0); the mutant now fails it in every block size, losing a different number of bounces in each (5 of 9 at 256, 6 at 1 and 7): block-dependent as well |
| envelopes left to decay (no flush) | `test_no_subnormal` fails: 744 622 subnormal voice-frames |

## Deviations from the plan

1. **Retrigger margin ×1.3** (plan: "no click larger than the hit itself", i.e. ×1.0). The crossfade starts from the old
   sound's last value while the new one starts at its own first sample: a snare or high tom retriggered at its peak
   steps up to ×1.26 a fresh hit's largest step. 32 samples (0.7 ms) of fade; documented in docs/KIT.md.
2. **CPU budget lines moved beyond the unallocated 526** (plan: take from the 526). The KIT's first estimate was
   2.8 × its line. Carlos approved: KIT 880 → 2 460, sequencer 120 → 220, the reserve to exactly 10 % (490) and
   cuts to FM, CLOUD, WEAR, REVERB, ECHO, TAPE, MIX, PUMP, LIMITER. The frame is fully allocated (6 cycles left).
   Reason in docs/BUDGETS.md, "The 03-02 rebalance".
3. **The kick's pitch fall is measured at color 0.** At the default color the FM blip skews the first half cycle
   (735 Hz); the fall itself is the same.
4. **The onset gap check compares each measured gap with the exact gap I1 · rᵏ** (±1 sample), not one rounded gap
   × r with the next: rounding made that test flaky by construction.
5. **The event stays 16 B**: a thrown ball is marked by `bounce = NPIQ_BOUNCE_THROW` inside the queue, not a new
   field. At 20 B the target compiler copied events with `memcpy`, which core/ must not link; the deny list now
   names `memcpy`, `memset` and `memmove`.
6. **Snare default color 60** (plan: 40 for all). At 40 the snare had 19 % of its energy above 2 kHz, under the
   30 % threshold; at 60, 48 %.
7. **KIT render restructured for cost**: one voice at a time over a chunk, each kind of voice its own inlined
   function, state in a local copy, the crossfade in its own loop. Same arithmetic in the same order: golden
   unchanged.
8. **Cost tool gap**: `npiq_kit_trigger` (per hit) is not estimated: its `switch` compiles to a `tbh` jump table
   the tool doesn't follow.


## RT review (rt-safety-reviewer)

Entry points (called from the render, the DMA half-buffer interrupt once wired in 03-03): `npiq_seq_block`,
`npiq_kit_trigger` (per event), `npiq_kit_render_add` (per block; `npiq_kit_tick` = the same for 1 frame).
Target: pi32v2, JieLi clang 4.0.1. No plugin format; checklist sections A–D applied as adapted in SPECIAL-FLOWS.

Call graph on the target (objdump -mcpu=r3 of build/target/cost.elf):
- `npiq_kit_render_add`: no calls (voices, SVF, sine, rng, decay all inlined); a chunk loop (<= 256 frames); per voice a crossfade loop (<= 32) and the rest.
- `npiq_kit_trigger`: no calls; one `tbh` jump table (the instrument switch), bounded.
- `npiq_seq_block`: calls `schedule_track` (static) and `npiq_clock_advance`; `ball_hit` and `ball_emit` inlined.
- No libc, libm or compiler-runtime calls: `tests/check_core_symbols.sh` (DENY now also memcpy/memset/memmove).

| Section | Result |
|---|---|
| A. Forbidden | No allocation, lock, wait, I/O, printf, flash, OS call in any function of the graph (source read + symbol check). Integer divisions in `ball_hit` run once per RICOCHET hit; per bounce there is none (`keep16` multiply). |
| B. Contracts | `n = 0`: `npiq_seq_block` returns 0, `npiq_kit_render_add` leaves every value as it was. `max = 0` / full `out`: events counted in `dropped`, balls still advance (block-independent). Variable block size: event and audio block-independence checks (1/7/64/128/256/1000 + random). |
| C. Shared state | RT-01 carried (below). |
| D. Numeric | RT-02 found and fixed (below). No large reset in the callback: a voice's idle reset is 4 floats. |

RT-01 [S3] core/voice/kit.c `npiq_kit_trigger`, core/seq/seq.c `ball_hit` — settings (`k->set[]`, `kit_rico[]`,
  `trk[].rico`) are structs written field by field from outside the render.
  Rule: 20 §C (Bencina 2011, "Sharing data with the audio thread").
  Effect now: every field is clamped where it is read, so a torn read gives one hit with a mixed but safe setting.
  Fix (03-03, same as 03-01 RT-01): the UI edits a copy and hands it over at a block boundary.

RT-02 [S2] core/voice/kit.c voice envelopes — `penv`, `env2` and the clap's burst envelope kept decaying
  multiplicatively while the voice was still on, and went subnormal (kick FM blip after 126 ms; 744622 voice-frames
  in 5 s with every instrument at its longest decay). pi32v2 FTZ is unverified; a subnormal multiply can cost tens of
  cycles on an FPU without it.
  Rule: 20 §D (denormals; "Denormal numbers in floating point signal processing applications", Laurent de Soras 2005).
  Fix applied: every envelope below 1e-20 is flushed to 0 after each chunk of at most 256 frames (the fastest
  decay that reaches it falls < 2 decades in a chunk, far from FLT_MIN). New test `test_no_subnormal`, blocks of
  1, 256 and 1000: 0 after the fix, 744622 voice-frames before (the negative check). KIT golden 8f882216 unchanged (1e-20 is under the resolution of
  every sum it enters).

RT-03 [S2] deadline — static estimate over budget: KIT 1229 cycles/frame (x2 = 2459 vs NPIQ_CYC_KIT 880), sequencer
  109 cycles/frame (x2 = 218 vs NPIQ_CYC_SEQ 120). Within the 4896-cycle frame ceiling, but over their lines.
  Resolved: Carlos moved the lines (KIT 2460, SEQ 220; docs/BUDGETS.md, "The 03-02 rebalance"), and the KIT's
  crossfade got its own loop: KIT 1180 (x2 = 2360, 96 %), SEQ 109 (x2 = 218, 99 %).

RT-04 [S3] core/voice/kit.h `npiq_kit_render_add` — the voice loop uses restrict; `lr` overlapping `k` would be
  undefined. Fix applied: contract written in kit.h.

Not estimated: `npiq_kit_trigger` (the cost tool does not follow `tbh` jump tables). Per event, not per frame;
listed as a cost-tool gap.

Count: S1 0, S2 2 (RT-02 fixed, RT-03 resolved), S3 2 (RT-01 carried to 03-03, RT-04 fixed).
Black boxes: none (all source in-tree; no library code on the target).
Verdict: approved with S3 (RT-01 open for 03-03).
