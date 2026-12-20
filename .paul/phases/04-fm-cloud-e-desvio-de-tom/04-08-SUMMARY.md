---
phase: 04-fm-cloud-e-desvio-de-tom
plan: 08
subsystem: engine, ui, app
tags: [sound, fm, cloud, patch-in-pattern, sound-screen, golden, cost, ram-code]
requires:
  - phase: 04-07
    provides: the per-TRACK block compare-and-apply at call start (pitch_take), the app's whole-block edit path (want.pblk)
  - phase: 04-06
    provides: FM and CLOUD in the engine, factory patches, SEL + ALGORITHM, the CLOUD in XIP
provides:
  - a sound block per pitched TRACK in the pattern (npiq_fm_sound 76 B, npiq_cloud_sound 52 B; own, factory, the whole patch)
  - the engine applying a changed block at a call's start from its own copy (sound_take, sound_applies), PITCH over it
  - the SOUND screen (EDIT): FM algorithm and envelope, CLOUD filter / oscillators and envelopes, value rows
  - the app's SOUND edits (knobs, SEL layer, SEL + EDIT, SEL + ALGORITHM back to factory in one handover)
  - golden sound_beat; UI scenes sound-fm, sound2-fm, sound-cloud, sound2-cloud, sound-kit
affects: [04-09 aliasing audit and phase close, phase 7 storage / undo / project load, M0 calibration]
tech-stack:
  added: []
  patterns:
    - "A whole patch in the pattern is compared word by word (may_alias words) with the engine's copy and copied with volatile stores: no memcpy in core/"
    - "own 1 beats a factory request; the request is remembered and plays at own 0"
    - "Host-only band hashes (band_snap / bands_moved) prove a knob moves pixels through the real edit path"
key-files:
  created:
    - core/voice/fm_patch.h, core/voice/cloud_patch.h
    - tests/test_sound_track.c, tests/mutate_engine_sound.py, tests/golden/sound_beat.sha256
    - app/npiq/tests/sound.txt, app/npiq/tests/sound_demo.txt
  modified:
    - core/seq/pattern.h, core/seq/seq.c, core/engine.{h,c}, core/seq/demo.{h,c}, core/voice/fm.h, core/voice/cloud.h
    - ui/stage.{h,c}, ui/strings.h
    - app/npiq/app.c, app/npiq/live.{h,c}
    - host/render.c, host/ui_render.c, tests/test_ui.c, tests/check_app_sim.py
    - tests/mutate_engine_{fm,cloud,pitch}.py, tools/cost/render_cost.py, tools/cost/cloud_cost.py, Makefile
    - docs/CORE.md, docs/FM.md, docs/CLOUD.md, docs/UI.md, docs/APP.md, docs/CONTROLS.md, docs/BUDGETS.md, docs/FLASH-MAP.md, CHANGELOG.md
key-decisions:
  - "FM_GLUE_MAX 142.3 → 143.5 and CLOUD_GLUE_MAX 87.9 → 89.5 (the sound block's per-call compare), Carlos 2026-12-19"
  - "An edit acts from each voice's next note; live mid-note changes deferred"
patterns-established:
  - "Struct copies in core/ are byte or word copies (demo_copy, sound_take): the target's check_core_symbols refuses memcpy"
duration: ~3 h (apply, checkpoint)
started: 2026-12-19T21:00:00-03:00
completed: 2026-12-19T23:00:00-03:00
description: "The FM and CLOUD patches live in the pattern per TRACK (own / factory), the engine applies a changed one at call start, and EDIT opens the SOUND screen with the algorithm, filter and envelope figures, editable from the knobs"
type: Summary
about: "npiq FW-1"
---

# Phase 4 Plan 08: SOUND screen, the patch saved in the pattern — Summary

**The FM and CLOUD TRACKS now carry their whole patch in the pattern (own 0 = the factory patch chosen, own 1 = the
pattern's own). The engine applies a changed block once at a call's start, with the PITCH block over it. EDIT opens
the SOUND screen: FM algorithm and operator envelope, CLOUD filter with oscillators and the two envelopes, all
editable from KNOB 1–4 and the SEL layer.**

## Performance

| Metric | Value |
|--------|-------|
| Duration | ~3 h (apply → checkpoint) |
| Tasks | 4 of 4 (3 auto, 1 checkpoint) |
| Commits | 2f2f646, 40d1614, 4302308, 35c715a, 803b370 |
| Files | ~45 modified or created |

## Acceptance Criteria Results

| Criterion | Status | Notes |
|-----------|--------|-------|
| AC-1: The sound block plays the pattern's patch, only when asked | Pass | Every old golden and hash unchanged (gcc, clang, every block size); own 1 with factory copies = fm_beat / cloud_beat bit for bit; edited block = pool set directly; engine owns its copy, `sound_applies` 0 over 10 000 unchanged calls; PITCH applies over the patch in force, one combined apply; clamp pattern side; FM mode change forgets routes (held-key ownership tested); next-note rule tested and documented; precedence tested; 10 000 random blocks under sanitize: no NaN / Inf, peak bounded (`test_sound_track`, 9 tests, 46 checks) |
| AC-2: The factory choice and own | Pass | SEL + ALGORITHM → own 0 with `factory` recorded, request and block in one frame; render held: the sound switches once (`sound.txt`); first knob turn copies the patch in force (own 1); SEL + EDIT back to own 0; PITCH `patch` values from the patch in force (`live_pitch_patch`) |
| AC-3: SOUND screen, FM | Pass | Algorithm figure (operators wired per algorithm, carriers on the output line, feedback loop length = fb, height = level, focus operator in TRACK colour, ratios); page 2 envelope on the 100 ms / 1 s / 10 s / 40 s span; value rows; knob and SEL rows as stated; own 0 marked `patch` |
| AC-4: SOUND screen, CLOUD | Pass | Filter figure (Hz and dB rulers, resonance peak to +26 dB, 12 dB/oct, fenv reach mark, N small waves); page 2 amp (TRACK colour) and filter (GRID grey) envelopes; knobs and SEL rows as stated |
| AC-5: Screen rules | Pass | Band by band, `ui_stage` 3 384 B; all 31 knob slots move pixels in bands 1–4 through the real edit path (`sound.txt`, band hashes); EDIT pages, HOME / ENV / LFO leave, EDIT LED lit; KIT / TAPE one label; strings only in strings.h (`ui-rules`); 5 scenes appended, 13 earlier unchanged |
| AC-6: Nothing regresses; cost, RAM, size stated | Pass | test / sanitize / target / cost / app-test / demo-app / app-device (built only) / emu-smoke pass; sound_beat equal at 7 block patterns, gcc = clang; worst call start counted; FM 143.5 / CLOUD 89.5 over their lines shown at the checkpoint, accepted; `npiq_engine` 20 592 ≤ 24 576; pattern 2 608 → 2 736 B, file room 12 256 B; RAM code 31 324 of 32 768, CLOUD in XIP; mutants sound 18/18, FM 18/18, CLOUD 17/17, PITCH 20/20 |

## Accomplishments

- The sound is now part of the pattern, so it will be saved with it (phase 7) and two patterns can sound different
  with the same factory patches.
- The SOUND screen draws the engine itself (the algorithm's wiring, the filter's shape), not a list of numbers, and
  every knob visibly moves the figure.
- The precedence and next-note rules are defined, tested and documented, so no call plays a mix of two patches.

## Task Commits

| Task | Commit | Type | Description |
|------|--------|------|-------------|
| Task 1: core/ sound block, engine apply, golden | `2f2f646` | feat | fm_patch.h / cloud_patch.h, sound structs and setters, sound_take, sound_beat, test_sound_track, 18/18 mutants, RT approved with S3 |
| Task 2: SOUND screen in ui/ | `40d1614` | feat | ui_sound, algorithm / envelope / filter figures, live_sound, five scenes, test_ui |
| Task 3: app, cost, docs, emu-smoke | `4302308` | feat | EDIT / knobs / SEL / SEL + EDIT / SEL + ALGORITHM, sound.txt, check_app_sim sound, sound_demo, cost model, docs |
| Task 4: checkpoint | `803b370` | docs | Carlos approved; FM_GLUE_MAX and CLOUD_GLUE_MAX recorded |

## Decisions Made

| Decision | Rationale | Impact |
|----------|-----------|--------|
| `FM_GLUE_MAX` 142.3 → 143.5 | `sound_take`'s per-call compare (19 words) | Whole render 5 073.6 vs 4 496 at ×2, left to M0 |
| `CLOUD_GLUE_MAX` 87.9 → 89.5 | `sound_take`'s per-call compare (13 words) | Same |
| Next-note rule kept | The voices copy the patch at note-on; live changes would change the DSP and cost | Live sweeps on held notes deferred |

## Deviations from Plan

### Summary

| Type | Count | Impact |
|------|-------|--------|
| Auto-fixed | 7 | Essential; no scope creep |
| Moved | 1 | Knob-moves-pixels test in the app script, not test_ui |
| Deferred | 3 (from the audit) + 1 (audit scope) | Logged below |

**Total impact:** fixes needed for the target build and for the plan's own wording; nothing added.

### Auto-fixed Issues

1. **memcpy in `demo.o` on the target** (Task 1): struct copies → volatile byte copy `demo_copy` (first named `copy_bytes`, which clashed with `seq.c`'s in the app's unity build).
2. **Mutant "mode change keeps the routes" missed** (Task 1): `test_fm_mode_change` now checks a held key's ownership is cleared.
3. **Stale mutant patterns** in `mutate_engine_fm` / `_cloud` / `_pitch` (Task 1): re-pointed, all still caught.
4. **Cost model** (Task 1): `sound_take`'s loop trips added; `cloud_cost.py` reads `cloud_patch.h`.
5. **UI layout** (Task 2): value column moved to x 60 (it touched the label), envelope baseline 102 (span label clipped), feedback loop height exactly fb px, carrier check only on row 1.
6. **`stage.c` stringop-overflow** (Task 2): number buffer 8 B.
7. **`sound.txt`** (Task 3): label ids off by one (regex hit a comment), page-1 edit needed an EDIT tap, a page probe removed while KIT has focus.

### Moved

- The AC-5 pixel test (every knob slot moves pixels in bands 1–4) runs in `app/npiq/tests/sound.txt` through the real
  edit path and `live_sound`, not at view level in `test_ui` (Task 2 EVIDENCE, "Deviation"). 31 slots, not 32: the
  FM's page-2 SEL + KNOB 4 has no setting.

### Deferred Items

From the audit:
- Live (mid-note) parameter changes, e.g. a filter sweep on a held pad (voice DSP and cost; a later plan).
- KIT SOUND page (the KIT's settings are already in the pattern; a later plan).
- Undo of an own 0 that drops edits (phase 7, SAVE held).
- CLOUD fields not editable: level, velocity sensitivity, phase reset keep the factory value.

## Issues Encountered

| Issue | Resolution |
|-------|------------|
| `make cost` over two lines | Shown at the checkpoint; Carlos accepted both |
| RAM code margin 1 444 B of 32 768 | Stated in BUDGETS; anything new in the audio path in 04-09 or phase 5 must count it |
| `ui/stage.o` 7 318 → 12 306 B XIP text | XIP, not RAM; stated |

## Skill audit

| Expected | Invoked | Notes |
|----------|---------|-------|
| /dsp-implementer, /rt-safety-reviewer | ✓ | Task 1 (core/); RT approved with S3 (RT-10 knob sweep re-prepare, RT-11 CLOUD set_patch from XIP) |
| /aliasing-auditor | – | no new waveform; required at the phase 4 close (04-09) |

## Next Phase Readiness

**Ready:**
- 04-09 closing: aliasing audit over FM, CLOUD and the KIT hats (including the clamped extremes), MTS SysEx, the
  phase's deferred items, phase transition.
- Phase 7 storage: the pattern now holds everything a project needs to sound the same (2 736 B, room 12 256 B).

**Concerns:**
- RAM code 1 444 B left; whole render 113 % of the line at ×2; both decided at M0.
- A knob sweep re-prepares the patch every frame (RT-10, S3): cost counted, cache misses of the CLOUD in XIP (RT-11) only at M0.

**Blockers:** None for 04-09.

---
*Phase: 04-fm-cloud-e-desvio-de-tom, Plan: 08*
*Completed: 2026-12-19*
