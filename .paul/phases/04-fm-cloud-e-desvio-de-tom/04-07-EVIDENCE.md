# 04-07 EVIDENCE — PITCH screen, PITCH DEVIATION per TRACK, RICOCHET rise

## Task 1 — core/

Skills: /dsp-implementer loaded before the work, /rt-safety-reviewer before it closed (report below).

### What was built
- `core/seq/pattern.h`:
  - `npiq_track_pitch` (16 B) in `npiq_track_cfg`. The TRACK settings grow from 596 to 612 B (static assert).
  - `npiq_pattern_pitch_set` clamps on the UI side; `npiq_track_pitch_same` is the render's compare.
- `core/voice/vev.h`: `int16_t cents` replaces two pad bytes; the event stays 8 B (static assert).
- `core/voice/vpitch.h` (new; static inline, so it never crosses RAM code and XIP):
  - the MIDI 0..127 clamp;
  - the merge of the block over the patch's pmod settings;
  - "pitch now";
  - the pitch word.
- `core/voice/fm.c`:
  - the TUNING in force is `fm->table` / `fm->ref`;
  - `pitch_apply` runs from `npiq_fm_set_patch` and `npiq_fm_set_pitch`;
  - the rise goes into `note_cents`;
  - `NPIQ_FAR(npiq_pmod_cfg_clamp)` in `npiq_fm_patch_clamp` (the item deferred from 04-06).
- `core/voice/cloud.c`:
  - the same, plus the spread re-prepared (`cl_prep_spread`, one source for the patch and the block) and the DRIFT
    depth;
  - `NPIQ_CLOUD_FAR` on the calls out of the XIP pool.
- `core/engine.c`:
  - `pitch_take` compares and copies the block field by field at the call's start;
  - one apply per TRACK a call, combined with a patch change;
  - the rise is copied into the event;
  - live notes carry 0;
  - `pools_words` → `fm_words` / `cloud_words` once a call.
- `core/seq/demo.c` `npiq_pattern_pitch_demo`; `host/render.c --pitch-demo`; golden `pitch_beat`.

### Results

**Goldens and hashes**

| Item | Value |
|---|---|
| core | d065e8d6, unchanged |
| kit | 8f882216, unchanged |
| fm_beat | 0e87274d, unchanged |
| cloud_beat | 4ce52326, unchanged |
| cloud_demo | 03313963, unchanged |
| fm hash | aeb52a04, unchanged |
| cloud hash | 981c5389, unchanged |
| UI | 9 scenes, unchanged |

All of these were checked on gcc and clang.

**New golden `pitch_beat`:**
- Hash `66e60cb9b2539e019e5824d85ee44a916d239a476c9a1d6b628890c6819aeed8`, the same on gcc and clang.
- Equal at blocks 1, 7, 64, 128, 256, 1000 and random.
- Peak −10.8 dBFS.

**`tests/test_pitch_track.c`:** 24 054 checks, 0 failed.

| Test | What it shows |
|---|---|
| `test_own0_and_inert_blocks` | own 0 with any other values, and any KIT / TAPE block: samples identical over 2 000 calls of 77 frames. FM and CLOUD blocks: 2 applies. Zero blocks: 0 applies. |
| `test_own1_pitch` | FM just on D, note 66: `pm.target` = `npiq_pitch_cents` to < 0.01 cent. CLOUD 12-TET: −300.00. Back to own 0: the patch's table, ref and DRIFT. |
| `test_apply_counter` | 10 000 unchanged calls → 0 applies. One change → 1. Patch + block in one call → 1 apply, block over the new patch. A later patch keeps the block. The CLOUD block leaves the FM alone. The CLOUD spread comes from the block. |
| `test_next_note_vs_at_once` | A sounding note keeps its TUNING pitch; DRIFT depth changes at once; the next note is in the new table. |
| `test_rise` | Bounce k = k × r to 0.01 cent on FM (+100) and CLOUD (−50). Count 16 at ±1 200 is held at MIDI 127 / MIDI 0. Rise 0 → no cents. |
| `test_live_rise0` | A live note's event has cents 0. |
| `test_mono_bounce_glides` | LEAD (mono): every rising bounce is a legato note (`g_left` > 0). |
| `test_words` | Over 6 000 calls of 13..109 frames, against the voices' own increments (FM: `npiq_pmod_hold` on a copy; CLOUD: the oscillators' steps inside a tick): every word within 0.1 cent and every DRIFT word within 0.05. |
| `test_clamp` | 10 fields clamped; `sizeof(npiq_pattern)` = 2 608. |

**Mutations**

| Script | Caught | Notes |
|---|---|---|
| `mutate_engine_pitch.py` | 20/20 | New. One mutant first missed: "rise on a live note" in `route_live` is equivalent, because `route_chunk` re-puts the live note with cents 0. It was re-pointed to that line and is now caught. |
| `mutate_engine_fm.py` | 18/18 | Two patterns re-pointed: `fm_begin` now tests the patch change positively. |
| `mutate_engine_cloud.py` | 17/17 | One pattern re-pointed. |
| `mutate_cloud.py` | 20/20 | |

**Builds and sizes**
- `make test`, `make sanitize`, `make target`: all rc 0. Core symbols ok (16 objects): no memcpy or libc.
- Sizes on the target:

| Item | Before | Now | Limit |
|---|---|---|---|
| `sizeof(npiq_engine)` | 19 976 | 20 196 | 24 576 |
| `sizeof(npiq_pattern)` | 2 544 | 2 608 | |

- `sizeof(npiq_engine)` on the host: 20 064 → 20 288.
- Project file: the estimate is 9 744 B, with 12 256 B of room (docs/FLASH-MAP.md); `check_store_map` ok.
- `tests/sizeof_engine.c` now fails the target build if the pattern passes 12 288 B.

### RT review (/rt-safety-reviewer)

Entry point: `npiq_render`, in the audio interrupt. Call graph added by 04-07:
- `pools_begin` → `fm_begin` / `cloud_begin`:
  - → `pitch_take`, which calls `npiq_track_pitch_same` and makes 10 field stores;
  - → `npiq_fm_set_patch` | `npiq_fm_set_pitch` → `pitch_apply` → `npiq_vpitch_cfg` (inline, 16 B struct copy) and
    `npiq_pmod_set` ×V;
  - → `NPIQ_CLOUD_FAR(npiq_cloud_set_patch | npiq_cloud_set_pitch)` → `cl_pitch_apply` → `cl_prep_spread`
    (`npiq_cloud_spread`) and `NPIQ_CLOUD_FAR(npiq_pmod_set)` ×V.
- `fm_chunk` / `cloud_chunk`: `route_seq_note` (+ cents) → pool `apply` → `note_cents` / `cl_note_cents` →
  `npiq_tuning_get`, `npiq_pitch_cents`, `npiq_vpitch_clamp`.
- `pools_words` → `fm_words` / `cloud_words`: reads only; 4 volatile stores per TRACK.

Findings against the RT checklist (doc 20):
- **§A (allocation, lock, I/O):** none in any function above. Struct copies are ≤ 16 B (`npiq_pmod_cfg`,
  `npiq_vev`), inline on clang 4.0.1; the target symbol check confirms no memcpy.
- **§B (call contract):** n = 0 returns before the words. The apply is bounded: at most one `pmod_set` per voice per
  TRACK a call, whatever the UI does (RT-02 rule of 04-02 and 04-04).
- **§C (sharing with the UI):**
  - The block is read only from `pat[live]`, which the render owns after the handover; the UI writes the other buffer
    (RT-01).
  - `pitch_in` is render-owned.
  - The words are single aligned 32-bit stores with one writer (the render).
- **§D (numbers):**
  - The float → int of the tenths is guarded (held at ±32 767 before the cast: no UB).
  - The clamp keeps the pitch inside the range tested and audited.
  - No new filter state, so no new subnormal source.

RT-08 [S3] `core/engine.c` `cloud_words` — a first version read a `const float` table (`cl_inv_n`) from RAM code.
That table sits in flash rodata, and its cache misses are outside the cost model.
- Rule: 20 §D (cost-model completeness); the same class as RT-03 of 04-04.
- Fix (applied): a branch on n = 2 (static assert `NPIQ_CLOUD_OSC_MAX == 2`). No table.

RT-09 [S3] `pitch_word` / `pitch_drift` — the two words of a voice are not one atomic pair.
- Rule: 20 §C1 (data shared without a lock-free pair).
- Accepted and documented in `docs/PITCH.md`: they are for display only, and are at most one call (one frame) apart.

Black boxes: none. Every function reached has source in `core/`.

**Verdict:** approved with S3 (RT-08 fixed, RT-09 documented).
