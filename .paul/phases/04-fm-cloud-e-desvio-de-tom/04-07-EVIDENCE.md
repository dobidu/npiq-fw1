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

## Task 2: the PITCH screen (`ui/`)

Commit 5789ffa, then two drawing changes folded into Task 3 (KNOB 4's label `unison` as AC-4 names it; on an empty
TRACK page 2 shows its one label in the figure's band only).

- `UI_SCREEN_PITCH`, the view model `ui_pitch` (68 B) in `ui_stage` (3 266 B on the host); `ui_pitch_x`,
  `ui_pitch_px` (LENS ±50 cents, sharp up, over-range flag); page 1 `pitch_lane_band`, page 2 `drift_fig_band`, the
  knob row `pitch_knob_band`. 29 new strings in `ui/strings.h` (`make ui-rules` ok).
- `live_pitch` / `live_pitch_patch` in `app/npiq/live.c` build the view from the settings in force and the render's
  words. `host/ui_render --scene pitch-*` runs the engine itself on the PITCH demo until a set moment.
- `tests/test_ui.c` `test_pitch`: each class's dot to 1 px against its cents, the clip and mark past ±50 cents
  (±50.0 not over, ±50.1 over), band 2 lit only at the sounding voices' classes, the empty TRACK's one label.
  131 checks, 0 failed.

| Scene | sha256 (first 16) |
|---|---|
| pitch-fm | e34bcfb416cca89a |
| pitch-cloud | e2ee4ef000ee6cbb |
| pitch2-cloud | 94d43dba20930725 |
| pitch-kit | d716fc0770d41cc8 |

UI golden `ui.sha256`: bf1fef1bf48c4b4e → f3c25fa20590466b (scenes appended) → 56c2e34d1c7ec1de (unison label);
both with REASON in `tests/golden/README.md`. **The 9 old scene hashes are unchanged** (diffed line by line against
the file before 04-07). gcc = clang: `ui golden ok (gcc): 13 scenes`, `ui golden ok (clang): 13 scenes`.

Screen RAM: the canvas stays `NPIQ_RAM_CANVAS` 23 040 B (≤ 24 KiB); no framebuffer.

## Task 3: the app, cost, docs, emu-smoke

### The app

- LFO opens PITCH, LFO again turns the page, HOME / ENV leave it; LFO lit on PITCH (`lit_lfo`), ENV not.
- KNOB 1–4 → `pitch_knob`: the whole block in `want.pblk[2]` / `want.pset[2]`, written by the handover with
  `npiq_pattern_pitch_set`, in the same publish as the STAGE's deltas (waits on a PENDING publish like them).
  First turn copies the requested patch's values (own 1); SEL + KNOB 1 the reference; SEL + LFO own 0.
- The view: the focus TRACK's words read once a frame in `follow_render`; a change redraws bands 2–4 (page 2: 1–4);
  `live_pitch` once a frame when bands 0–4 are dirty. A focus change on PITCH redraws the knob row too (found by the
  `pitch` check: the KIT showed the CLOUD's labels).
- `app/npiq/tests/pitch.txt`: 66 expects, 0 failed. Among them: the patch's values shown and marked (`pitch_depth
  15`, `pv_patch 1`), one KNOB 1 detent → in the pattern within one handover (`pat_own 1`, `pat_table 1`,
  `pat_depth 15` copied), the reference and the table wrap, an edit during play lands within one handover (`spin K2
  -40` → `pat_depth 0` 30 ms later), page 2's four knobs, SEL + LFO → `pat_own 0` and the patch's values back, CLOUD
  DRIFT and unison, KIT no-op, `pitch_applies 7` while playing, `bands_max < 3`.
- `tests/check_app_sim.py pitch`: no red; band 1 of the FM shot (just, reference C) equal to `ui_render --scene
  pitch-fm` pixel for pixel; labels on FM and CLOUD; the DRIFT figure on page 2; the KIT one label, knob row empty.
- Every earlier script unchanged and passing (`simulator scripts ok: stage audio controls steps keys time time2 fm
  cloud pitch`).
- `make demo-app` → `build/demo-app/pitch_demo.wav` 56.6 s, peak −11.7 dBFS, and `pitch-demo-*.png`.

### Cost (`make cost`, × 2, cycles/frame)

| | now | line |
|---|---|---|
| KIT + SEQ | 3 060.5 | 3 063 |
| engine FM code (worst call start: patch + PITCH apply, + compare, + words) | 141.3 | `FM_GLUE_MAX` 142.3 |
| FM pool | **848.6** | waiver 846.8 — **over by 1.8** |
| CLOUD pool | 931.6 | waiver 948.0 |
| engine CLOUD code (same worst case, + words, + `pools_words`) | **87.9** | `CLOUD_GLUE_MAX` 84.0 — **over by 3.9** |
| whole render | 5 069.9 | 4 496 (printed, not a gate) |

`make cost` exits 1 on the two FAIL lines. They are not hidden and no line was moved: both go to the checkpoint.
`tools/cost/render_cost.py` now counts `pitch_take`, `pitch_apply` / `cl_pitch_apply` (inside the patch change and on
their own), `fm_words` / `cloud_words` and `pools_words` (fixed at 0 in R like the other `pools_*`).

### Device build and RAM (`make app-device`, built, **not installed**)

- First build failed twice on reach, both fixed:
  - `npiq_vpitch_cfg` emitted out of line (`static inline` not inlined by clang 4.0.1 -Os) → `vpitch.h` helpers are
    `NPIQ_INLINE` (always_inline), as `core/util/hot.h` asks of helpers both sides call.
  - `live_pitch` (XIP) called `npiq_tuning_get` (RAM) directly → `NPIQ_FAR(npiq_tuning_get)`, with
    `app/npiq/units/ui_unit.c` defining `NPIQ_FAR` as `PLAT_FAR`.
- `.app_ram` **31 052 B** in 103 functions of `NPIQ_RAM_RAMCODE` 32 768 (1 716 left; 04-06: 29 568). CLOUD in XIP.
- `sizeof(npiq_engine)` target 20 196 ≤ 24 576; `sizeof(npiq_pattern)` 2 608.

### emu-smoke (a hint, not acceptance; offline under `unshare -rn`)

```
boot: first non-blank frame at 160 ms
screen at 1900 ms vs ref_demo.png: identical (0 of 57600 pixels differ)
screen at 11500 ms (playing): 7 colours, 210 pixels changed since 1900 ms
audio vs host_instrument.wav (44118 Hz, RMS -31.0 dBFS): correlation 1.0000 at lag 1965 samples (44.5 ms)
emu-smoke: pass (a hint, not an acceptance criterion)
```

### Suite

`make test` rc 0 (gcc + clang; every golden unchanged, pitch_beat 66e60cb9 at 7 block patterns, 13 UI scenes),
`make sanitize` rc 0, `make target` rc 0 (core symbols ok), `check_budget_doc` ok, `check_store_map` ok.

## Task 4: checkpoint (human-verify)

Carlos, 2026-12-19: "ouvi e vi, tudo ok". He listened to `build/demo-app/pitch_demo.wav`, looked at
`build/ui/pitch-*-x3.png` and read the cost and RAM figures. **Approved**, the two figures over their lines included:
- `FM_POOL_WAIVER` 846.8 → 848.6;
- `CLOUD_GLUE_MAX` 84.0 → 87.9.

Both are recorded in `tools/cost/render_cost.py` and `docs/BUDGETS.md`. `make cost` now exits 0 with no FAIL.
`core/budget.h` is unchanged.
