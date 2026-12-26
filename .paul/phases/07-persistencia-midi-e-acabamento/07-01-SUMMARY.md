---
phase: 07-persistencia-midi-e-acabamento
plan: 01
subsystem: core/seq (SCENES), core/mix (mute), core/pitch + engine routing (cents), app/npiq (STAGE page 2, OP keys), ui
tags: [scenes, morph, mute, pitch-deviation, cents, stage, golden, mutation, c99]
requires:
  - phase: 05-signal
    provides: the SIGNAL block and the mix ramp (the mute rides it), the master WEAR macro
  - phase: 04-fm-cloud-pitch
    provides: the PITCH block, npiq_pmod per voice, the note events' cents (the RICOCHET rise)
  - phase: 03-clock-seq-kit
    provides: DRAG / JITTER per TRACK and KIT instrument, the edit/publish handover, STEPS / KEYS
provides:
  - npiq_track_signal.mute (the off level through the ramp; keeps sequencing, keying the PUMP, recording the TAPE)
  - npiq_track_pitch.cents (±50, FM and CLOUD): on the note's event (engine route_put) and on sounding notes (npiq_pmod_set shift)
  - core/seq/scene.[ch]: npiq_scene take / apply / near_b (rounded lerp, mutes at 50 %)
  - the app's SCENES A/B as the source of truth for DRAG, JITTER, cents, WEAR, mutes; STAGE page 2 morph; OP5/OP6; REC + OP1-OP4
  - scene_beat golden fb34ee15; UI scenes stage2-morph, stage-scenes; tests/mutate_scene.py 35/35
affects: [07-02 (stores the SCENES: version byte reserved), 07-03 (morph and mute CCs), 07-05 (REC LAYER legend), M0 (RAM code line)]
key-files:
  created: [core/seq/scene.c, core/seq/scene.h, tests/test_scene.c, tests/mutate_scene.py, tests/golden/scene_beat.sha256,
            app/npiq/tests/scenes.txt, .paul/phases/07-persistencia-midi-e-acabamento/07-01-EVIDENCE.md]
  modified: [core/seq/pattern.h, core/seq/seq.c, core/seq/demo.[ch], core/mix/mix.c, core/pitch/pmod.[ch], core/voice/vpitch.h,
             core/engine.c, core/budget.h, app/npiq/app.c, app/npiq/steps.[ch], app/npiq/keys.[ch], app/npiq/live.c,
             ui/stage.[ch], ui/strings.h, host/render.c, host/ui_render.c, Makefile, tests/*, docs/*, CHANGELOG.md]
key-decisions:
  - "NPIQ_RAM_RAMCODE 45 568 -> 46 080 (Carlos, 2026-12-26, the M1 stop): .app_ram 45 784, 296 B left"
  - "Cents ride the note's event (engine routing) and npiq_pmod_set shifts a sounding note: the pmod tick is unchanged, FM pool at its 848.6 waiver"
  - "The SCENES are the app's source of truth; the handover applies them last, after any whole PITCH / SIGNAL / master block and after a div or length change, then clamps DRAG"
  - "Checkpoint approved (Carlos, 'aprovado'): scene_beat, the PNGs, the morph shown with a sign like JITTER"
patterns-established:
  - "No struct copy in core/: clang 4.0.1 turns struct assignment (and copy loops) into a memcpy call core/ cannot link; build field by field"
  - "A per-sample or per-tick add that crosses a waiver moves to the event (once a note) or to the setter (once a change)"
duration: ~1 day (APPLY with one M1 stop)
started: 2026-12-26T06:30:00-03:00
completed: 2026-12-26T16:00:00-03:00
description: "SCENES A/B with morph: mute through the mix ramp, PRESETS cents sounding on FM/CLOUD, STAGE page 2 morph, OP5/OP6 and REC+OP mutes; every older golden byte-identical"
type: Summary
about: "npiq FW-1"
---

# Phase 7 Plan 01: SCENES A/B with morph — Summary

**Two SCENES (DRAG and JITTER per TRACK and KIT instrument, PITCH cents, WEAR, mutes) with a morph on the STAGE's
page 2. OP5 / OP6 pick A or B whole. REC + OP1–OP4 mutes a TRACK smoothly while it keeps time. PRESETS now sounds,
±50 cents on FM and CLOUD. Every golden made before this plan is byte-identical.**

## Performance

| Metric | Value |
|--------|-------|
| Tasks | 2 auto + 1 checkpoint (approved) |
| Commits | 5280b00 (prediction), 5802756 (Task 1), 87c5113 (Task 2) |
| Files | 71 changed since 65bfba8 (+2 275 / −150), plan files included |

## Acceptance Criteria Results

| Criterion | Status | Notes |
|-----------|--------|-------|
| AC-1: zeroed fields change nothing | Pass | Prediction committed first (5280b00). Every existing audio and UI golden byte-identical under gcc and clang |
| AC-2: mute silent, smooth, keeps time | Pass | test_mix test_mute: gains 0, the step bounded by the ramp, unmute exact, FM voices identical, the muted KIT keys the PUMP. test_tape test_mute_records: a muted TAPE records |
| AC-3: PITCH DEVIATION on FM and CLOUD | Pass | test_pitch_track test_cents: ratio 2^(c/1200) to 1e-4, clamps, KIT and TAPE refused, held notes follow within 2 ticks, own 0 and own 1, live note and raw-99 clamp. test_pitch test_off: glide lands on target + offset. M4 in scenes.txt (PITCH first turn, SEL + LFO, SEL + EDIT). SEL + ALGORITHM's factory reset is not scripted: it never writes the PITCH block |
| AC-4: morph exact and monotone | Pass | test_scene: ends exact, monotone, reference lerp, mutes at 50 %, the rest of the pattern unchanged, clamps, idempotent, round trip |
| AC-5: the STAGE plays it | Pass | app/npiq/tests/scenes.txt (M3 at 30 / 80, M5, M6, S2, S5), test_steps test_scene_keys, test_keys; strings in ui/strings.h (`morph`); ui-rules ok |
| AC-6: scene_beat golden | Pass | fb34ee15, deterministic, blocks 1/7/64/128/256/1000/random, gcc = clang. test_scene test_engine_bars: per-bar onsets equal the unmorphed beat's (S1); the bars at 100 % have FM's gains 0 and cents +30/−40 |
| AC-7: budgets hold | Pass via M1 | Engine 24 564 of 24 576. Cost: FM pool 848.6 (waiver 848.6), engine FM code 123.2 / 143.5, CLOUD pool 931.6 / 948.0, engine CLOUD code 69.4 / 89.5, KIT + SEQ 3 062.7 / 3 063. **.app_ram crossed its line**: work stopped, Carlos raised NPIQ_RAM_RAMCODE to 46 080; now 45 784. SRAM free 9 824 B. App SCENE state 2 × 44 + 2 B |
| AC-8: tests and mutants | Pass | make test (gcc, clang), sanitize, app-test, ui-rules, target, cost, app-device: rc 0. mutate_scene 35/35; the other 14 scripts all killed (cloud 20, engine_cloud 17, engine_fm 18, engine_pitch 20, engine_sound 18, fm 26, fx 43, live_tape 16, mix 33, mts 20, pump 35, scope 32, tape 133, wear 27) |

## Accomplishments

- **SCENES and morph.** `core/seq/scene.[ch]` gives take, apply (a rounded lerp; mutes at 50 %) and near_b; it is
  UI-side code in XIP. In the app, A and B are the source of truth for what they hold, edited at the nearest SCENE.
- **Mute.** One byte in the SIGNAL block selects the off level through the existing ramp. A muted TRACK keeps
  sequencing, keying the PUMP and recording to the TAPE.
- **The PITCH DEVIATION sounds.**
  - Cents travel on the note's event.
  - A change shifts the sounding note's base and glide target, so neither the pmod tick nor the pool's note-on cost
    grows.
- **The STAGE.**
  - Page 2: the morph knob and its bar.
  - Status band: a / b and the mutes.
  - Muted LANES are drawn dotted.
  - OP5 / OP6 pick a SCENE; REC + OP1–OP4 mutes, in both KEYS and STEPS.

## Deviations from Plan

| Type | Count | Impact |
|------|-------|--------|
| Auto-fixed | 6 | Essential (target link, cost waiver, review fixes, stale scripts) |
| Line moved with Carlos | 1 | NPIQ_RAM_RAMCODE +512 |
| Deferred | 1 | B-only render not made |

1. **Cents mechanism.** The plan put the add in the pmod tick, but that put the FM pool at 849.1 against its 848.6
   waiver. An add at note-on still gave 848.7. The cents now ride the note's event (`route_cents`, clamped). The
   setter shifts a sounding note. The prediction's mechanism changed; its result did not.
2. **memcpy on the target.** clang 4.0.1 made struct copies into `memcpy` calls in `npiq_vpitch_cfg`, in scene take
   and in the demo's `*b = *a`. All are now written field by field.
3. **M1 stop.** `.app_ram` reached 45 756 B against 45 568. Carlos chose option A, a +512 B line. docs/BUDGETS.md has
   the per-function growth.
4. **RT review (approved with S3).**
   - RT-01: `route_cents` now clamps, with a test for raw cents of 99.
   - RT-02: a comment fixed.
   - RT-03, a jump of the held pitch on a cents change, is by design.
5. **Mutants.**
   - Three first misses got tests: the offset clamp, the glide target, the live-note cents.
   - A live-note cents path was found dead and reverted.
   - The mask on the mutes' stray bits is an equivalent mutant: left out, with a note.
   - The 12 older scripts lacked `scene.c` in their core lists, and engine_pitch's pattern had gone stale. Both fixed.
6. **Tests.** `controls.txt` used to expect PRESETS on the KIT to store 7. PRESETS now does nothing there, so it
   expects 0.
7. **Deferred.** The checkpoint offered an A-only render (`scene_a_only.wav`) but no B-only one. B is heard in
   scene_beat's bars at 100 %.

## Next Phase Readiness

**Ready:**
- 07-02 can store the SCENES: `npiq_scene` is 44 B, carries a version byte, and has take / apply.
- 07-03 can map CCs to the morph and the mutes. Each is one app variable; the change goes through `scn_changed()`.

**Concerns:**
- Margins:
  - RAM code has 296 B left.
  - The engine has 12 B left.
  - KIT + SEQ is at 3 062.7 of 3 063.
- The FM pool is exactly at its waiver. Any added audio-path work needs a decision.
- A note can reach MIDI 127 + 50 cents (the offset comes after the clamp of the rise). This is stated, not tested by
  the aliasing audits.

**Blockers:** none.

---
*Phase: 07-persistencia-midi-e-acabamento, Plan: 01 · Completed: 2026-12-26*
