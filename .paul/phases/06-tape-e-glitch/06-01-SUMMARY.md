---
phase: 06-tape-e-glitch
plan: 01
subsystem: core/tape, engine wiring (mix, PUMP, seq loop word), app controls, aliasing audit, cost model
tags: [tape, looper, overdub, varispeed, reverse, halfband, hermite, track4, aliasing, budget, c99]
requires:
  - phase: 05-desvio-de-sinal
    provides: mix bus and limiter (05-01), WEAR (05-02), half-band converters (05-03), PUMP (05-04), RAM code layout (05-07)
provides:
  - core/tape: a 256 KiB int16 line at Fs/2 (5.94 s) recording the worn master (after WEAR, before the limiter, its own playback included)
  - overdub (dub 0-100 %, input 0-100 %), int16 clamp counted, first pass sets the loop from TRACK 4's pattern
  - varispeed 25-200 % with a 20 ms glide, reverse, 4-point Hermite + half-band interpolator, forward head at the integer 3 (T1)
  - head gap (two-run zone + positional window), crossfaded restarts, the seam's weight, O(1) erase with a fade
  - TRACK 4 in the mix and the PUMP (4 TRACKS), the seq's per-chunk loop word, app REC/KNOB/SEL+EDIT controls
  - make alias-tape (docs/ALIASING.md "Phase 6"), make demo-tape, the cost model's tape_part, golden tape_beat
affects: [06-02 slices + sequencer, 06-03 glitch LAYER, 06-04 TAPE screens, M0 CPU calibration (render x2 9 347.3), RAM margins (engine 44 B, .app_ram 124 B)]
key-files:
  created: [core/tape/tape.h, core/tape/tape.c, tests/test_tape.c, tests/mutate_tape.py, host/tape_tone.c,
            tools/alias/tape_aliasing.py, app/npiq/tests/tape.txt, docs/TAPE.md, tests/golden/tape_beat.sha256,
            .paul/phases/06-tape-e-glitch/06-01-EVIDENCE.md]
  modified: [core/engine.c, core/engine.h, core/npiq.h, core/mix/mix.c, core/mix/mix.h, core/pump/pump.c,
             core/pump/pump.h, core/seq/seq.c, core/seq/seq.h, core/seq/pattern.h, core/seq/demo.c, core/seq/demo.h,
             core/voice/kit.c, app/npiq/app.c, app/npiq/live.c, app/npiq/live.h, app/npiq/units/core_unit.c,
             ui/stage.c, ui/stage.h, ui/strings.h, host/render.c, host/ui_render.c, tests/t.h, tests/test_core.c,
             tests/test_echo.c, tests/test_engine.c, tests/test_pitch_track.c, tests/test_pump.c,
             tests/sizeof_engine.c, tests/mutate_*.py (10 scripts), tools/cost/render_cost.py, Makefile,
             docs/ALIASING.md, docs/BUDGETS.md, docs/CONTROLS.md, docs/CORE.md, docs/MIX.md, docs/PUMP.md,
             tests/golden/README.md, CHANGELOG.md]
key-decisions:
  - "T1 (a): the forward read head starts at the integer NPIQ_TAPE_HEAD 3, not D 2.518: the read at 100 % is flat (was -13 dB at 10 kHz); an overdub drifts 22 us earlier a pass"
  - "TAPE cost 851.5 cycles/frame x2 against NPIQ_CYC_TAPE 100 accepted as reported until M0; whole render 9 347.3 (208 %)"
  - "Aliasing T2-T5 accepted (Hermite images, half-band transition, varispeed fold, int16 clamp); remedies costed and on file"
  - "npiq_seq_stop, npiq_kit_silence, npiq_pump_panic moved to XIP for RAM code room; deviations 1-12 approved"
patterns-established:
  - "A delay measured on a broadband click's centroid is biased by IIR half-band dispersion: measure on a low sine's phase"
  - "Read heads on integer positions make interpolator taps weightless: test the wrap at a fraction explicitly"
  - "Cost of a loop with a rare branch: costliest iteration per sample, events split out as NOINLINE functions"
  - "Mutant scripts that link the engine list every core file, including ones they do not mutate"
duration: two sessions
started: 2026-12-23T19:00:00-03:00
completed: 2026-12-24T05:30:00-03:00
description: "TAPE engine on TRACK 4: a 5.94 s Fs/2 line recording the worn master with overdub, varispeed 25-200 %, reverse, head gap and O(1) erase; every older golden bit for bit; T1 applied at the checkpoint; cost and aliasing reported"
type: Summary
about: "npiq FW-1"
---

# Phase 6 Plan 01: TAPE engine Summary

**TRACK 4 is now a tape. It records the worn master after WEAR and before the limiter, with its own playback
included, into a 256 KiB int16 line at Fs/2 (5.94 s). It overdubs with dub and input 0–100 % and plays back at
25–200 % (20 ms glide) or reversed. Restarts are crossfaded, a head gap keeps the read away from fresh writes, and
erase is O(1). An empty TAPE leaves the bus bit for bit, so all 25 older goldens are unchanged. One new golden,
`tape_beat`, was added. At the checkpoint Carlos listened to both demos and accepted every recommendation. T1 was
applied: the forward head now starts on an integer, so the read at 100 % is flat.**

## Performance

| Metric | Value |
|--------|-------|
| Duration | two sessions (plan and audit 2026-12-23; apply 2026-12-23 → 2026-12-24) |
| Tasks | 3 of 3 (2 auto, 1 checkpoint:human-verify) |
| Commits | 3d7abf7 (plan), a2a478d (audit), 844405e (aliasing grid), a9df35c (apply + checkpoint) |
| Files | 59 changed in a9df35c, +3 379 / −103 (1 golden) |

## Acceptance Criteria Results

| Criterion | Status | Notes |
|-----------|--------|-------|
| AC-1: The line and the state are the app's | Pass | The app owns the 262 144 B line and `npiq_tape` (1 760 B on the target). `tape_line_fits` asserts the line against `NPIQ_RAM_TAPE`. Attach zeroes both at init and never in the audio path. A NULL or short line is refused (`test_attach`). Engine 24 464 → 24 532 B (44 B left). No budget.h line moved |
| AC-2: Record and overdub | Pass | The tap is after WEAR and before the limiter (`test_engine_wiring`; the hot-bus test is deviation 12). The write is `s = h·16384·input + old·dub`, clamped and counted. The first pass is armed and waits for TRACK 4's loop start; it is cut by disarm, stop or panic, and under 512 samples it is empty. Ramps, punch out, the loop word and a tempo change are covered. 60 s at 100/100 stays bounded and finite |
| AC-3: Play, varispeed and reverse | Pass | The round trip is D = 2.518, measured at 2.5193. Tests cover the glide, crossfaded jumps, the seam, the head gap (two-run zone), reverse, `stopped`, `mix_skip` and `nan`. Blocks 1, 7, 64, 256 and random give the same output bit for bit, gcc = clang, including reversed overdub at 141 %. T1: 8 kHz passes one pass at −0.00 dB, and an overdub moves 0.48 half-rate samples earlier a pass, as computed |
| AC-4: Erase and the app | Pass | REC with focus TAPE arms it. KNOB 1–4 on SOUND page 1 set speed, rev, dub and input (labels in `ui/strings.h`, ≤ 6 letters). SEL + EDIT erases it (fade, then len 0). The settings share TRACK 4's slot with PITCH; `sizeof(npiq_track_cfg)` is unchanged and `pitch_set` refuses TRACK 4. Panic disarms it. `tape.txt` passes in `make app-test` |
| AC-5: Nothing else moves; cost, aliasing and RT stated | Pass, with costs and aliasing over the line (accepted) | 25 older goldens and 30 UI scenes are bit for bit, as predicted in 3d7abf7. TAPE costs 851.5 cycles/frame ×2 against 100, and the whole render 9 347.3 (208 %); both are reported and accepted until M0. `make alias-tape` puts 10 of 25 cases over the threshold, all with cause and remedy, and T2–T5 were accepted. RT review: approved with S3 (RT-01 denormal flush fixed and tested). Mutants: 380/380 across 13 scripts, and 71/71 for `mutate_tape.py` after T1 |

## Accomplishments

- A playable tape loop on the master: record, overdub, varispeed and reverse. Block-split independent and bounded
  under runaway feedback (the clamp is counted, not silent).
- The forward read is flat at 100 % (10 kHz −0.1 dB, was −13.1) at no cycle cost (T1).
- Adding the TAPE changed no older golden: 25 goldens and 30 UI scenes, bit for bit.
- `make alias-tape`, `make demo-tape` and the cost model's `tape_part` rerun the evidence.

## Task Commits

| Task | Commit | Type | Description |
|------|--------|------|-------------|
| Plan | `3d7abf7` | docs | 06-01 PLAN, the golden prediction committed before any code |
| Audit | `a2a478d` | docs | 4 must-have and 6 strongly-recommended findings applied |
| Task 2: grid | `844405e` | docs | phase 6 TAPE aliasing threshold and grid, before measuring |
| Tasks 1–2 + checkpoint | `a9df35c` | feat | core/tape, wiring, app, tests, mutants, cost, aliasing, docs, EVIDENCE, T1 |
| Task 3 | — | checkpoint | Carlos: "ouvi a demo, aceito as recomendações, pode seguir" |

The apply went in as one commit. Tasks 1 and 2 shared files, and the mutation scripts change the tree while they
run.

## Files Created/Modified

| File | Change | Purpose |
|------|--------|---------|
| `core/tape/tape.h`, `tape.c` | Created | the TAPE: begin/play/rec, heads, zone, windows, decimator flush, `NPIQ_TAPE_HEAD` |
| `core/engine.c`, `.h`, `npiq.h` | Modified | attach/arm/erase API, the TAPE in `bus_chunk` (play before the mix, rec before the limiter) |
| `core/mix/*`, `core/pump/*` | Modified | 4 TRACKS, `npiq_mix_mono`/`npiq_mix_skip`, the fourth PUMP amount |
| `core/seq/*`, `core/voice/kit.c` | Modified | TRACK 4's loop word, the TAPE settings in the pattern, XIP moves |
| `app/npiq/*`, `ui/*` | Modified | REC arm, KNOB 1–4, SEL + EDIT erase, labels |
| `tests/test_tape.c`, `mutate_tape.py` | Created | 149 checks, 71 mutants |
| `tests/*` (others), `mutate_*.py` | Modified | 4 TRACKS, `T_ENGINE_HOST_SLACK`, re-anchors, `core/tape/tape.c` in source lists |
| `host/render.c`, `host/tape_tone.c`, `tools/alias/tape_aliasing.py` | Modified/Created | `--tape-demo`, `--tape-hold`, the aliasing tool |
| `tools/cost/render_cost.py` | Modified | `iter_path`, `tape_part`, MIX/PUMP at 4 TRACKS |
| `Makefile` | Modified | test_tape, tape_beat golden, `alias-tape`, `demo-tape` |
| `docs/TAPE.md` | Created | design, cost, aliasing, demo |
| `docs/ALIASING.md`, `BUDGETS.md`, `CONTROLS.md`, `CORE.md`, `MIX.md`, `PUMP.md`, `CHANGELOG.md` | Modified | phase 6 audit and T1, budgets and decision, controls, API |

## Decisions Made

| Decision | Rationale | Impact |
|----------|-----------|--------|
| T1 (a): forward head at the integer 3 | 100 % is the TAPE's normal speed. A head at D's fraction 0.518 made the read a low-pass that compounds pass after pass | Flat read at no cost. Drift is 22 µs earlier a pass (1 ms after 45 passes). The 200 % fold (T4) is now unmasked: 10 kHz at −12.3 dBFS, was −25.3. `tape_beat` regenerated with REASON (206757f0…) |
| Cost accepted as reported | Same as FM and CLOUD: the static model is an upper bound, and M0 calibrates | No line moves. The render ×2 is 9 347.3 (208 %) |
| T2–T5 accepted | Images sit under material that WEAR already darkens. The fold is the varispeed's character. The clamp is reached only by overdub accumulation | Remedies on file: 6-point read (+30), polyphase read (+80, 2 KiB), longer half-band (+20), ADAA1 clamp (+25) |
| XIP moves and deviations 1–12 | `.app_ram` needed room for the wiring | `.app_ram` 45 444 of 45 568 (124 B left) |

## Deviations from Plan

### Summary

| Type | Count | Impact |
|------|-------|--------|
| Design changes found by tests | 3 | two-run zone, the seam's weight, first-pass cap = the line |
| Constants/placement | 3 | `MIN_LEN` 512, `NPIQ_TAPE_LEN` in tape.h, three calls a render instead of one |
| Build/RAM | 3 | XIP moves, `NPIQ_NOINLINE` on events, `T_ENGINE_HOST_SLACK` |
| Test form | 2 | an equivalent mutant removed; the hot-bus test at +6 dB |
| Scope additions | 1 | `host/tape_tone.c`, `--tape-demo`/`--tape-hold` |
| Checkpoint follow-up | 2 | T1 applied; the alignment test measures on a sine's phase |

**Total impact:** no scope creep. Each deviation is in EVIDENCE with its reason. Carlos approved all of them at the
checkpoint.

### Notable

- **The zone is two runs.** With one run, a restart mid-chunk with an odd loop count lost writes at block 1 vs 256.
- **The seam's weight** replaced a seam crossfade. With dub > 0 the old step persisted (`test_gap`). `tape_beat` was
  regenerated with REASON.
- **XIP moves.** `npiq_seq_restart` could not move: it calls RAM code, and XIP → RAM relocations are truncated.
- **The alignment measure.** After T1 the click-centroid measure read a round trip of 2.13. The half-bands'
  dispersion biases the centroid once the head is off D. A 300 Hz sine's phase reads 2.519, as computed. Heads 2,
  2.518, 3 and 4 all fit D = 2.518 on the phase measure.
- **`test_wrap_taps`.** With the head on integers, the mutant "first tap not wrapped" escaped, because at fraction 0
  that tap weighs 0. The new test reads a sine at 141 % through len → 0 at a fraction, with len 10 001 so that i = 0
  is hit.

### Deferred Items

- Aliasing T2–T5 accepted; the remedies are costed in docs/ALIASING.md. → STATE Deferred
- The TAPE's XIP cache misses (audit deferred 4) are left to the M0 calibration. → STATE Deferred
- From the audit, by design: soft clip (decided: T5 accepted), stereo TAPE (mono, HANDOFF §5.1), persistence of the
  audio (volatile; phase 7 saves the settings).
- The USB input to the TAPE (HANDOFF §12 #4), deferred by Carlos when phase 6 was planned.

## Issues Encountered

| Issue | Resolution |
|-------|------------|
| First full mutant run caught 48 of 70 | 22 tests added, each named by its mutant's subject |
| Hot-bus test: line peak 0.315 (feedback converged at centre pan) | TRACK 4 at +6 dB, dub 0 |
| Older mutant scripts did not build | `core/tape/tape.c` added to the 10 scripts that link the engine |
| `mutate_mix.py`: 2 anchors not found | re-anchored on `bus_chunk(..., loop)` and the rec/limiter pair |
| Cost model gave 879 cycles/frame for a branchy loop | `iter_path`: costliest iteration per sample, events NOINLINE and counted once |
| RT-01: decimator state could reach subnormals | flush below 1e-15 once a call; `test_denormal` and a mutant |
| After T1: alignment check failed, then a mutant escaped | phase-based alignment, `test_wrap_taps` |

Skill audit: all required skills invoked ✓ (/dsp-implementer on Task 1; /rt-safety-reviewer on Task 1, approved with
S3; /aliasing-auditor on Task 2). The T1 change touched only the head's start position, which the RT review
already covered.

## Next Phase Readiness

**Ready:**
- 06-02 (slices + sequencer) can build on the line, `len`, the heads and TRACK 4's loop word.
- 06-03 (glitch LAYER) and 06-04 (TAPE screens) can read the UI words: `rec`, `len`, `passes`, `clamps`.

**Concerns:**
- RAM is tight: the engine has 44 B left, `.app_ram` 124 B, and SRAM 10 736 B free with the 256 KiB line. Slices
  and screens must live in the app or in XIP.
- The render ×2 is 9 347.3 against 4 496 (208 %, static upper bound). M0 decides.
- The play loop's costliest iteration is 701 cycles a half-rate sample. A steady-path split is a cheap first cut if
  M0 needs it.

**Blockers:**
- None for the host. The TAPE's [M0] items (CPU, XIP cache, listening on the device) wait for M0.

---
*Built with PAUL Framework v1.4 · https://chrisai.cv/skool · https://youtube.com/@chris-ai-systems*
*Phase: 06-tape-e-glitch, Plan: 01*
*Completed: 2026-12-24*
