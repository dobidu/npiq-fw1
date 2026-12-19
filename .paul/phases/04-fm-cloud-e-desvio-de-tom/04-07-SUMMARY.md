---
phase: 04-fm-cloud-e-desvio-de-tom
plan: 07
subsystem: engine, ui, app
tags: [pitch, tuning, drift, ricochet-rise, pitch-screen, golden, cost, ram-code]
requires:
  - phase: 04-01
    provides: core/pitch (TUNING tables, npiq_pitch_cents, pmod DRIFT / glide / vibrato)
  - phase: 04-06
    provides: the shared FM / CLOUD routing (route_*, npiq_vev), the CLOUD in XIP behind NPIQ_CLOUD_FAR
  - phase: 03-07
    provides: the sequencer's RICOCHET rise (e->cents) and the TIME screen's page model
provides:
  - a PITCH block per pattern TRACK (npiq_track_pitch, 16 B; own 0 = the patch's pitch)
  - the engine applying a changed block at a call's start, over the patch (pitch_take, set_pitch)
  - RICOCHET rise sounding on FM and CLOUD, the pitch held to MIDI 0..127
  - per-voice pitch words for the UI (pitch_word, pitch_drift)
  - the PITCH screen (LFO), pages 1 and 2, in ui/ and the app
  - golden pitch_beat 66e60cb9; UI scenes pitch-fm, pitch-cloud, pitch2-cloud, pitch-kit
affects: [04-08 SOUND screen and the patch in the pattern, 04-09 aliasing audit and MTS SysEx, M0 calibration]
tech-stack:
  added: []
  patterns:
    - "A per-TRACK setting in the pattern is compared at each call's start with the copy the render last applied; applied only on a difference, at most once a call"
    - "A PITCH edit in the app is a whole block (want.pblk), not a delta: the first turn copies the patch's values"
    - "Helpers shared by RAM code and XIP are NPIQ_INLINE (always_inline); UI → core RAM calls go through NPIQ_FAR"
key-files:
  created:
    - core/voice/vpitch.h
    - tests/test_pitch_track.c
    - tests/mutate_engine_pitch.py
    - tests/golden/pitch_beat.sha256
    - app/npiq/tests/pitch.txt
    - app/npiq/tests/pitch_demo.txt
  modified:
    - core/seq/pattern.h, core/seq/seq.c, core/voice/vev.h
    - core/voice/fm.{h,c}, core/voice/cloud.{h,c}, core/engine.{h,c}, core/seq/demo.{h,c}
    - ui/stage.{h,c}, ui/strings.h
    - app/npiq/app.c, app/npiq/live.{h,c}, app/npiq/units/ui_unit.c
    - host/render.c, host/ui_render.c, tests/test_ui.c, tests/check_app_sim.py
    - tools/cost/render_cost.py, Makefile
    - docs/PITCH.md, docs/CORE.md, docs/UI.md, docs/APP.md, docs/CONTROLS.md, docs/BUDGETS.md, docs/FLASH-MAP.md, CHANGELOG.md
key-decisions:
  - "FM_POOL_WAIVER 846.8 → 848.6 (the rise's cents and the clamp in each note-on), Carlos 2026-12-19"
  - "CLOUD_GLUE_MAX 84.0 → 87.9 (the PITCH compare and apply, the pitch words), Carlos 2026-12-19"
  - "KNOB 4 on PITCH page 1 is labelled unison (AC-4), the CLOUD's spread"
patterns-established:
  - "Block compare at call start + apply counter (pitch_applies) proves an unchanged block costs no apply"
  - "UI scenes that need live voices run the engine itself to a set moment (host/ui_render --scene pitch-*)"
duration: ~3h (plan, audit, apply, checkpoint)
started: 2026-12-19T19:15:00-03:00
completed: 2026-12-19T20:40:00-03:00
description: "PITCH per TRACK: a PITCH block in the pattern applied by the engine, RICOCHET rise sounding, pitch words, and the PITCH screen (12 pitch classes, DRIFT figure) in the app"
type: Summary
about: "npiq FW-1"
---

# Phase 4 Plan 07: PITCH screen, PITCH DEVIATION per TRACK, RICOCHET rise — Summary

**Each pattern TRACK now carries its own PITCH block (TUNING, DRIFT, glide, vibrato, unison), the engine applies it
over the patch when it changes, the RICOCHET rise sounds on FM and CLOUD, and LFO opens the PITCH screen: 12 pitch
classes with each voice's whole DEVIATION live, and a DRIFT figure on page 2.**

## Performance

| Metric | Value |
|--------|-------|
| Duration | ~3 h (plan 19:15 → checkpoint 20:29) |
| Tasks | 4 of 4 (3 auto, 1 checkpoint) |
| Commits | df4df4c, 5789ffa, 60316b8, 1a29a03 |
| Files | ~45 modified or created |

## Acceptance Criteria Results

| Criterion | Status | Notes |
|-----------|--------|-------|
| AC-1: PITCH block sets each pitched TRACK's pitch, only when asked | Pass | Every old golden and hash unchanged on gcc and clang at every block size; just on FM with CLOUD 12-TET to 0.01 cent; clamp on the pattern side; back to own 0; compare at call start with `pitch_applies` (unchanged block → 0 applies); TUNING from the next note, pmod at once; KIT / TAPE blocks change no sample (`test_pitch_track`, 24 054 checks) |
| AC-2: RICOCHET rise sounds | Pass | Bounce k at k × r cents to 0.01 cent; r = 0 changes nothing; live notes rise 0; clamp to MIDI 0..127 at count 16, ±1200; mono bounce glides (`test_mono_bounce_glides`) |
| AC-3: The render publishes what PITCH draws | Pass | One word per voice (note, on, whole DEVIATION in tenths) + DRIFT word; checked to 0.1 cent at call ends; counted in `make cost`; tear between the two words documented (RT-09) |
| AC-4: PITCH page 1 | Pass | 12 classes, ZERO-LINE 12-TET, LENS ±50 cents with over-range mark; four bands; KNOB 1–4 TUNING / DRIFT / glide / unison ("-" on FM); SEL + KNOB 1 reference; own 0 marked `patch`, first turn copies (own 1), SEL + LFO back to own 0; KIT / TAPE one label; pixel test to 1 px; new golden scenes |
| AC-5: PITCH page 2 | Pass | DRIFT figure (ruler, anchor, cable reach = depth, float at the live DRIFT, at rest when silent) in bands 1–2, page-1 bands 2–3 in 3–4; knobs DRIFT rate, vib depth, vib rate, vib delay; LFO back to page 1, HOME STAGE, ENV TIME |
| AC-6: Nothing regresses; cost and RAM stated | Pass | test / sanitize / target / cost / app-test / app-device (built only) / emu-smoke all pass; 9 old UI scenes unchanged; pitch_beat equal at 7 block patterns, gcc = clang; worst call start (patch + PITCH apply + compare) counted; two figures over their lines shown at the checkpoint and accepted by Carlos; `npiq_engine` 20 196 ≤ 24 576; RAM code 31 052 of 32 768, CLOUD in XIP |

## Accomplishments

- The PITCH DEVIATION is now per TRACK and lives in the pattern, so it will be saved with it (04-08) and can differ
  between FM and CLOUD while the patch stays the sound.
- The RICOCHET rise, drawn since 03-07, is now heard.
- The PITCH screen shows what the voices actually play (the render's own pitch, not a model of it), with the same
  LANE and LENS language as STAGE and TIME.

## Task Commits

| Task | Commit | Type | Description |
|------|--------|------|-------------|
| Task 1: core/ PITCH block, rise, words, golden | `df4df4c` | feat | npiq_track_pitch, pitch_take / set_pitch, rise cents in npiq_vev, pools_words, pitch_beat, 20/20 mutants, RT approved with S3 |
| Task 2: PITCH screen in ui/ | `5789ffa` | feat | ui_pitch, pages 1–2, live_pitch, four scenes, test_pitch |
| Task 3: app, cost, docs, emu-smoke | `60316b8` | feat | LFO / knobs / SEL paths, pitch.txt (66 expects), pitch check, demo, cost model, device reach fixes |
| Task 4: checkpoint | `1a29a03` | docs | Carlos approved; waiver and CLOUD_GLUE_MAX recorded |

## Decisions Made

| Decision | Rationale | Impact |
|----------|-----------|--------|
| `FM_POOL_WAIVER` 846.8 → 848.6 | The rise's cents and the MIDI clamp add a few instructions to every note-on | FM line still decided at M0 |
| `CLOUD_GLUE_MAX` 84.0 → 87.9 | The PITCH compare / apply at call start and the pitch words | Whole render 5 069.9 vs 4 496 at ×2, still left to M0 |
| KNOB 4 label `unison` | AC-4 names it so; it is the CLOUD's spread | Golden scenes redrawn once with REASON |

## Deviations from Plan

### Summary

| Type | Count | Impact |
|------|-------|--------|
| Auto-fixed | 7 | Essential; no scope creep |
| Scope additions | 0 | — |
| Deferred | 3 (from the audit) + 0 new | Logged below |

**Total impact:** fixes needed for correctness on the device and for the plan's own wording; nothing added.

### Auto-fixed Issues

1. **Label `spread` → `unison`** (Task 2/3): AC-4 says unison. Fixed in `ui/strings.h`, scenes redrawn with REASON; the 9 old hashes unchanged.
2. **Empty TRACK on page 2 showed two labels** (Task 3, found by the `pitch` check): the label now sits in the figure's band only.
3. **Focus change on PITCH left the old knob row** (Task 3, found by the `pitch` check): `set_focus` redraws band 0 on PITCH.
4. **`npiq_vpitch_cfg` emitted out of line on the device** (Task 3, `make app-device` reach error): `vpitch.h` helpers are `NPIQ_INLINE`; goldens unchanged.
5. **`live_pitch` (XIP) called `npiq_tuning_get` (RAM) directly** (Task 3, reach error): `NPIQ_FAR(...)`, `ui_unit.c` defines `NPIQ_FAR` as `PLAT_FAR`; `live_pitch` takes the engine's TUNING bank.
6. **Cost model**: `npiq_fm_set_patch` / `npiq_cloud_set_patch` lost their voice loop to `pitch_apply` / `cl_pitch_apply`; `fm_words` is unrolled. `render_cost.py` composes them accordingly and fixes `pools_words` at 0 in R.
7. **Task 1** (in EVIDENCE): `cl_inv_n` table read from RAM code → branch (RT-08); stale mutant patterns in `mutate_engine_fm` / `_cloud` re-pointed; an equivalent mutant re-pointed.

### Deferred Items

From the audit, unchanged:
- Editing the 12 offsets of user TUNINGs (later plan; user tables are 12-TET until then).
- Pitch words to MIDI out (phase 7).
- Aliasing at the clamped extremes (note 127 + DRIFT / vibrato): 04-09 closing audit.

## Issues Encountered

| Issue | Resolution |
|-------|------------|
| `make cost` over two lines | Shown at the checkpoint, never hidden; Carlos accepted both figures |
| RAM code margin shrinks (1 716 B left of 32 768) | Stated in BUDGETS; watch in 04-08 |

## Skill audit

| Expected | Invoked | Notes |
|----------|---------|-------|
| /dsp-implementer, /rt-safety-reviewer | ✓ | Task 1 (core/); RT approved with S3 (RT-08 fixed, RT-09 documented) |
| /aliasing-auditor | – | no new waveform; required at the phase 4 close (04-09) |

## Next Phase Readiness

**Ready:**
- 04-08 SOUND screen: the pattern already carries a per-TRACK block applied at call start; the patch in the pattern
  can follow the same compare-and-apply pattern.
- The app's whole-block edit path (`want.pblk`) is a template for SOUND's edits.

**Concerns:**
- RAM code 31 052 of 32 768: 04-08's engine additions must stay small or move set-up code out of RAM.
- Whole render at ×2 113 % of the ceiling, FM and CLOUD lines over: all at the M0 calibration.

**Blockers:** None.

---
*Phase: 04-fm-cloud-e-desvio-de-tom, Plan: 07*
*Completed: 2026-12-19*
