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

### Tests (`tests/test_engine_fm.c`, gcc + clang + sanitizers; figures after Task 2's hardening)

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
- **Size.** `sizeof(npiq_engine)` is 17 624 on the host and 17 600 on the target (after Task 2), against the 24 576 limit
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

## Task 2: cost, RAM code and mutations

### `make cost` (AC-5)

The engine's FM code is out of line, one loop a function:
- `fm_live`, `fm_begin`, `fm_chunk`, `fm_seq_note`, `fm_offs_until`, `off_find`, `off_drop`;
- `render_cost.py` costs each with its own bound and composes them;
- every bound comes from `core/engine.h` and `core/voice/fm.h`, read by the script (no second literal).

| | × 2, cycles/frame | against |
|---|---|---|
| KIT + SEQ path | 3 060.9 | 3 063 (was 3 060.5) |
| SEQ | 226.0 | 240 (unchanged) |
| FM pool, V = 2, 12 events | 846.8 | `FM_POOL_WAIVER` 846.8 (Carlos 2026-12-18) |
| the engine's FM code | 142.3 | `FM_GLUE_MAX` 142.3 (measured, provisional: checkpoint) |
| of which, a patch change (`npiq_fm_prepare`) | 66.6 | (RT-05: now counted) |
| FM TRACK | 989.1 | `NPIQ_CYC_FM` 230: over the line, decided at M0 |

The first composition put the KIT + SEQ path at 3 063.9, over by 0.9. The FM's live-note branch sat inline in
`take_notes` and was counted 8 times a call. It moved out of line (`fm_live`) and is now counted in the FM part.

### RAM code (AC-5; `make app-device`, built and not installed)

Before 04-03 the app had no FM code. 04-02's `fm.c` and `pmod.c` were never linked into the app. Linking them showed
that every function they reach must be RAM code, or the link fails ("relocation truncated": RAM and XIP sit about
2 MiB apart).

- NPIQ_HOT markers were added in `fm.c` (prepare, band_table, band_of, env_now, voice_init, fm_init), `pmod.c` (cfg_clamp, sqrt_pos, set, init,
  soft1, tick, note, advance, hold_tick, hold) and `tuning.c` (tuning_get, pitch_cents, pitch_inc). These are markers
  only: the fm hash stays aeb52a04, and mutate_fm catches 26/26.
- The pool's set-up chain is RAM code too, because it shares the audio path's helpers. The engine's set-up (XIP)
  calls `npiq_fm_init` once through `NPIQ_FAR` (new in `core/util/hot.h`; the app's unit maps it to `PLAT_FAR`).

| | value |
|---|---|
| app RAM code | **29 464 B** in 89 functions, against `NPIQ_RAM_RAMCODE` **24 576**: over by 4 888 |
| the FM's share | about 10.5 KB (`npiq_fm_prepare` 1 918, `npiq_pmod_note` 564, `fm_chunk` 474, …) |
| SRAM (packed) | 114 484 of 475 136 used, 360 652 free |

The line is not moved. This goes to the checkpoint.

### Mutations (AC-7)

`tests/mutate_engine_fm.py` has 18 mutants of the engine's FM code. A mutant is caught if `test_engine_fm` fails
or the fm_beat render changes. **18 of 18 caught.** `tests/mutate_fm.py` still catches 26 of 26.

The first run caught 15 of 18. The fixes:
- **"event bound 4"**: no test went past 4 FM events in a chunk. The worst case now takes 3 keys every call with
  steeper balls, reaches 7 events, and the test asserts at least 7.
- **"gate ignores ownership"** was an equivalent mutant. A pending gate already means the sequencer holds its note:
  a key-down drops the gate. So `seq_own` was dead state and was removed. Ownership is now the pending table plus
  `live_own`.
- **"live retrigger takes the note"** was hidden by the test's 1-step pattern, which retriggered every step. The
  test now uses a 4-step pattern with one step on, so the gate really ends.
- The AC-1 patterns now play the KIT and TRACKS 2–3 as well, so the TRACK filter is tested.

## Task 3: the app (AC-6)

- **Patch**: SEL + ALGORITHM with the focus on FM cycles the factory patches. KNOB 1's column shows the number and
  name: off, bass, bell, lead, keys, from `ui/strings.h`, with a compile-time check against `enum npiq_fm_factory`.
- **KEYS**:
  - A key on TRACKS 1–3 is remembered (its note and TRACK) until release.
  - The release puts out a key-up first in the frame, with REC or SEL down too.
  - A key-up that does not fit waits for the next frame, and its key plays nothing new meanwhile.
  - Leaving KEYS releases every held note.
  - `tests/test_keys.c` has a new `test_key_ups`.
- **App script `fm`**:
  - The demo beat with KEYS (patch 4) is recorded 10 s and is equal to core's `--fm-patch 4` render.
  - A held key holds a voice for 1 s, and its key-up releases it.
  - Two held keys are released by SEQ.
  - 0 refused, 0 lost.
- **All 8 app scripts pass.** `make demo-app` adds `build/demo-app/fm_patches.wav`: each patch for 6 s, then DRAG
  +30 ms and JITTER 40 % on FM, then KEYS over the beat. Peak 0.41, nothing clips.
- `make app-device` builds; nothing is installed (M0).

### Deviations (Tasks 2 and 3)

| # | Plan said | Done | Why |
|---|---|---|---|
| D8 | NPIQ_HOT markers on fm only | Markers on `pmod.c` and `tuning.c` too, plus the set-up chain (`npiq_fm_init`, voice and pmod init) | The device link needs every function RAM code reaches to be RAM code. The plan's boundary allows markers. |
| D9 | (none) | `NPIQ_FAR` in `core/util/hot.h`, used once in `npiq_init_instrument` | An XIP → RAM call must go through a pointer (fm1-base `PLAT_FAR`). On the host it is a plain call. |
| D10 | "a patch choice on the existing STAGE knob page for FM" | SEL + ALGORITHM with the focus on FM (the printed "sound") | KNOB 1–4 on the STAGE are taken (DRAG, JITTER, length, div). SEL + ALGORITHM already picks the KIT's sound, so no knob changes meaning. |
| D11 | (none) | `seq_own` removed | It was dead state, and the mutation run proved it. Behaviour and goldens are unchanged. |
| D12 | (none) | KEYS: leaving KEYS releases held notes; a key-up waits when the frame is full | Without this, a note held while switching modes would stay stuck. |
| D13 | "carry-over counter" in the mutation list | No carry exists (D1). The live cap and event bound mutants replace it. | — |

## Task 4: checkpoint decision (Carlos, 2026-12-18)

"aceito as recomendações, pode seguir":
- **RAM code:** `NPIQ_RAM_RAMCODE` 24 576 → **32 768**, from the free packed RAM (`NPIQ_RAM_FREE` 26 624 → 18 432).
  The FM stays RAM code (option a). 29 464 B now fit, with 3 304 B left.
- **CPU:** `FM_GLUE_MAX` 142.3 (the engine's FM code, × 2) accepted; the pool stays on its 846.8 waiver; the FM line
  (230) is still decided at the M0 calibration.
- **Deviations D1–D13** accepted: no carry (3 live FM notes a call), stop releases only the sequencer's notes, patch
  on SEL + ALGORITHM, markers on pmod.c / tuning.c, `NPIQ_FAR`, `seq_own` removed, KEYS key-ups.
- **Patches and gate:** as built (one-step gate, levels lowered about 6 dB).
