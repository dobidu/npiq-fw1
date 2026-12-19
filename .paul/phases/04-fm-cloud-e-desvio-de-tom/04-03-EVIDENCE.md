# 04-03 EVIDENCE: FM TRACK in the engine

## Task 1: FM in the engine

### Goldens (audit-added first step)

The pool went in, and the routing after it. `make test` (gcc and clang) shows the three old goldens unchanged with
the FM on the audio path. They have not been regenerated.

| Golden | Hash | Status |
|---|---|---|
| core fixture | d065e8d6… | unchanged |
| KIT beat | 8f882216… | unchanged, and equal to `npiq_render --instrument` at blocks 1 7 64 256 1000 4096 random |
| UI | 9 scenes | unchanged |
| **fm_beat** (new) | 0e87274d66e07f1f… | `npiq_render --instrument --fm-patch 4`: the demo beat with KEYS. gcc = clang. Equal at blocks 1 7 64 128 1000 random |

Why the old goldens hold:
- The demo beat has TRACK 1 steps on, at velocity 90, so the engine does send FM events.
- Patch 0 (OFF) is `npiq_fm_patch_init`'s, byte for byte (`test_factory_default`). Every operator is at level 0, so
  the pool adds +0.0f into the mix, which changes no sample.

Patch levels: the first take of fm_beat had the FM 8.8 dB over the KIT in RMS (FM peak 0.12, sum 0.29). Before the
golden was recorded, every factory patch's voice level came down 8 steps, about 6 dB. That is a starting point;
Carlos tunes it by ear at the checkpoint. Only the README line for the recorded golden remains.

### Tests (`tests/test_engine_fm.c`, 20 285 checks, gcc + clang + sanitizers)

- **AC-1 events at their sample.** 40 random FM patterns covering:
  - every divisor, from 60 to 300 BPM;
  - DRAG ±40 ms, JITTER 0–100 %, live on or off, RICOCHET on every other run.

  3 059 events are compared one by one (sample, type, note, velocity) with a reference built from
  `npiq_seq_block`'s own event list. It applies the plan's gate rule independently, in 64 bits. All are equal. In
  every run `fm_offs_forced`, `fm_dropped` and `refused` are 0.
- **Legato.** With the mono LEAD patch at 120 BPM and 1/16, a step is 5 514.75 samples and the gate is
  2 × ⌈2 757.375⌉ = 5 516. Each gate off lands 1–2 samples after the next note-on: 18 of 18 boundaries. The voice
  stays held, and no note-on restarts the envelope.
- **AC-2 live notes and ownership.**
  - A key down sounds and a key up releases it, with one stamp for the pair.
  - A stray key up never reaches the pool.
  - A held key survives the sequencer's gates on the same note.
  - A key up for a sequenced note is ignored.
  - A key down takes a sequenced note over, and its pending gate is dropped.
  - The live cap: 5 notes pushed means 3 taken, then 2 in the next call.
- **AC-4 stop, panic, patch.**
  - Stop: the sequenced note's off lands at sample 0 of the next block and the held key keeps sounding.
  - Poly → poly patch change: the sounding note keeps going.
  - An unknown patch index is ignored.
  - Poly → mono: every voice stops and the owners are cleared.
  - Panic: the pool is idle and the owners and gates are cleared. The last 200 samples of the block are 0.
- **AC-4 worst case.** 1/32 at 300 BPM, JITTER 100 %, RICOCHET 16 on every step, live notes every other call, for
  20 000 chunks. At most 4 FM events in a chunk (bound 12). 0 forced, 0 dropped, 0 refused.
- **AC-3 block sizes.** The fm_beat golden is compared at blocks 1, 7, 64, 128, 1000 and random (Makefile).
- **Size.** `sizeof(npiq_engine)` is 17 640 on the host and 17 616 on the target, against the 24 576 limit
  (compile-time check). The FM pool is 3 320 (target 3 312), plus a 1 024-byte chunk buffer.

### RT review (/rt-safety-reviewer), the engine's new FM path

Entry point: `npiq_render`. It calls `take_fm_patch`, then `take_notes` (FM branch), then for each chunk
`fm_chunk`, which calls `fm_offs_until`, `fm_put`, `own_*`, `off_find`, `off_drop` and `npiq_fm_render`. The pool
side (`npiq_fm_render`, `npiq_fm_set_patch`, `npiq_fm_all_off`) was reviewed in 04-02 (RT-01–RT-03). None of the new
code is a black box.

**Section A: prohibited operations.**
- No allocation, lock, I/O or printf.
- No libc calls. `check_core_symbols` passes on gcc, clang and pi32v2.
  - Two zeroing loops compiled into a `memset` call on gcc -O2: the transport stop's `off_left = 0` loop, and the
    first `fm_out` clear.
  - Both were rewritten. The stop loop stores through a `volatile` pointer (at most 4 stores). The `fm_out` clear
    is folded into the mixing loop: the chunk buffer is zero at init and re-zeroed as it is read.
- Every loop is bounded by a constant:
  - live notes ≤ 3;
  - sequencer events ≤ 63;
  - pending gates ≤ 4, so `fm_offs_until` is at most 4 × 4;
  - the mix loop runs m ≤ 256 times.

**Section B: contracts.**
- n = 0: the render loop does not run.
- `out` is `e->fm_out`, outside the pool (RT-03 holds).
- Variable block size: the fm_beat golden is identical at 6 block patterns.
- `npiq_fm_set_patch` runs only in `take_fm_patch`, at a call's start, at most once a call (RT-01, RT-02 hold).

**Section C: communication.** Each new shared word is `volatile`, one aligned 32-bit word, with one writer:
- `fm_patch_req` is written by the UI and read once a call, then range-checked (an unknown index is ignored);
- `fm_notes`, `fm_offs_forced` and `fm_dropped` are written by the render.

Live FM notes come through the existing SPSC note ring. The note and velocity are masked and clamped there.

**Section D: numerical.** The FM path adds pool float output into the float mix. 04-02 reviewed denormals inside
the pool. `off_left -= m` cannot underflow, because every entry below m was emitted and dropped by
`fm_offs_until(m)` just before.

| Finding | Severity | Status |
|---|---|---|
| RT-04 [S1] `core/engine.c` take_transport / fm_chunk: zeroing loops compiled to `memset`. On the FM-1 that is a libc call from RAM code into flash. | S1 | **fixed** (see above); check_core_symbols catches it |
| RT-05 [S3] `npiq_fm_set_patch` costs `npiq_fm_prepare` (a few thousand cycles) once per patch change. This is not in the FM cost model. | S3 | open → Task 2 measures it against the 846.8 waiver |

Count: S1 0 open (1 fixed), S2 0, S3 1 (Task 2). Black boxes: none. **Verdict: approved with S3.**

### Deviations from the plan (Task 1)

| # | Plan / audit said | Done | Why |
|---|---|---|---|
| D1 | Carry events beyond 12 to the next chunk, counted as late; a test forces the carry | **No carry**: live FM notes capped at `NPIQ_ENGINE_FM_LIVE_MAX` = 12 − (2 steps + 3 bounces) − 4 pending = 3 a call; a 4th waits for the next call (the existing take rule). Past 12 is counted in `fm_dropped`, which needs a tempo jump. | The bound now holds by construction (compile-time check), so no event moves off its sample and there is no carry state. The forced-carry test became the worst-case and live-cap tests. |
| D2 | Transport stop: `npiq_fm_all_off` | Stop releases the **sequencer's** notes (gate offs at sample 0 of the next chunk, with their release tail). Live notes sound on until their key up. | A held key must not be cut by the transport. A release tail matches what the KIT does at a stop (voices ring out). Panic still uses `all_off`. |
| D3 | "KIT keeps refusing vel 0" | The KIT note path clamps vel 0 to 1 (unchanged 03-05 code). Documented as "plays at 1". | The plan's wording described the code wrongly. The behaviour is unchanged, so no golden moves. |
| D4 | Patch index in the pattern, or an engine slot | An engine slot: `fm_patch_req`, written by `npiq_fm_patch_select` and taken at a call's start. | `sizeof(npiq_pattern)` and the store map are unchanged. The patch is not saved with a pattern yet (SOUND screen, later). |
| D5 | (none) | `test_engine.c` `test_live_order`: its queue test moved from TRACK 1 to TRACK 2. | TRACK 1 now takes at most 3 a call (D1), and the test measures the 8-a-call take. |
| D6 | (none) | `app/npiq/units/core_unit.c` now includes tuning.c, pmod.c, fm.c, fm_sine.c and fm_patches.c, with `#undef FS/TICK/TICK_INV` between them. | Unity build: each file defines those macros for itself. fm.c and pmod.c are untouched. |
| D7 | (none) | Factory patch voice levels lowered by 8 (BASS 84, BELL 82, LEAD 80, KEYS 77), from host/fm_demo's values. | The FM was 8.8 dB over the KIT on the demo beat. These are starting points for the checkpoint. |
