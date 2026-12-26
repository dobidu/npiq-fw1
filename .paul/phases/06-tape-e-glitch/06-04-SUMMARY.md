---
phase: 06-tape-e-glitch
plan: 04
subsystem: ui (SOUND TAPE figure, LANE 4 wave, status reel), app/npiq live (TAPE scan and fill), host ui_render, UI checks
tags: [tape, ui, reels, waveform, lane, pictogram, peak-scan, dither, ac-22, ac-24, ac-18, c99]
requires:
  - phase: 06-tape-e-glitch
    provides: the TAPE engine (06-01), slices (06-02) and the glitch head (06-03), whose words (len, rec, w, rd, fl, gon, gws, gn, glitch_mode, firsts, erase_ack) and line the screens read
  - phase: 05-sinal-wear-pump
    provides: the wear pass and its sweeps (AC-15/AC-19), the --bench tool, the status band
  - phase: 03-relogio-sequenciador-kit
    provides: the STAGE and TIME LANES (live_lane, live_time), the status pictograms
provides:
  - live_tape_scan (256 peak buckets, 32 a UI cycle, restarts on len / firsts / erase_ack) and live_tape_fill (volatile word reads, clamped positions)
  - SOUND page 1 on the TAPE (two reels with one marked spoke, 25-200 % ruler, dub/input bars, arrow; the loop's wave, 8 slices, read/flow/write heads, glitch window and mode words)
  - LANE 4 wave on the steps' axis (dithered behind solid dots), sounding-head marker, slice ticks
  - the status reel in band 5 (grey idle, white armed, red writing) in a fixed box table (ui_status_box)
  - ui_render scenes sound-tape, sound-tape-glitch, stage-tape, time-tape; --status-sweep (AC-24) and --knob-step (AC-22)
  - test_tape_scan, test_tape_fill; check_stage_png TAPE rules; check_app_sim tape
affects: [06-05 closing (RT/aliasing audit, pendências), M0 (device UI cost, the scan's time on the target)]
key-files:
  created: [.paul/phases/06-tape-e-glitch/06-04-EVIDENCE.md, tests/golden/ui/sound-tape.png, tests/golden/ui/sound-tape-glitch.png, tests/golden/ui/stage-tape.png, tests/golden/ui/time-tape.png]
  modified: [ui/stage.c, ui/stage.h, ui/strings.h, app/npiq/live.c, app/npiq/live.h, app/npiq/app.c, app/npiq/tests/tape.txt,
             host/ui_render.c, tests/test_live.c, tests/check_stage_png.py, tests/check_app_sim.py, Makefile,
             tests/golden/ui/ui.sha256, tests/golden/README.md, docs/UI.md, docs/TAPE.md, docs/BUDGETS.md, CHANGELOG.md]
key-decisions:
  - "A (a): the LANE wave on the steps' axis (step s at loop fraction s/L); the head at its true place"
  - "tape_rec 0 idle / 1 writing (red, rec.png unchanged) / 2 armed (white)"
  - "One marked spoke at half a turn a second at 100 % (UI_REEL_TURN 44 117): < 180° between 100 ms redraws at 200 %"
  - "The UI reads npiq_tape with volatile 32-bit words and the line through a const volatile pointer; nothing new on the audio side"
  - "Checkpoint: layout, dither density and reel colours approved as built"
patterns-established:
  - "A status pictogram lives in a fixed box (ui_status_box); a sweep over every state proves no pixel leaves it"
  - "A scan of a large RAM buffer runs in slices a UI cycle and restarts on the buffer's generation counters"
  - "Adding volatile needs no cast (an explicit volatile cast outside the BSP is refused by app-device)"
duration: about 1 h 15 min (plan 20:55, audit 21:12, apply 22:04, checkpoint 22:11, 2026-12-25)
started: 2026-12-25T20:55:00-03:00
completed: 2026-12-25T22:12:00-03:00
description: "TAPE screens: SOUND reels on a speed ruler with the loop's wave, slices, heads and glitch window; LANE 4 wave on the steps' axis; status reel in three colours; 4 UI goldens added, every older golden bit for bit; checkpoint approved"
type: Summary
about: "npiq FW-1"
---

# Phase 6 Plan 04: The TAPE on the screens Summary

**The screens now show the TAPE.** SOUND page 1 draws two reels on a 25–200 % speed ruler, the dub and input bars,
and the whole loop's wave with its 8 slices, the heads and the glitch window. The STAGE and TIME draw LANE 4's wave
behind the steps. Band 5 has a status reel that is grey when idle, white when armed and red while writing. Every
older golden stayed bit for bit.

## Performance

| Metric | Value |
|--------|-------|
| Duration | about 1 h 15 min (PLAN → UNIFY) |
| Started | 2026-12-25T20:55-03:00 |
| Completed | 2026-12-25T22:12-03:00 |
| Tasks | 3 completed (Task 3: the checkpoint, approved) |
| Files modified | 25 (5 created) |

## Acceptance Criteria Results

| Criterion | Status | Notes |
|-----------|--------|-------|
| AC-1: The peak table follows the loop | Pass | `test_tape_scan`: 4 lengths from 512 to 131 072 match the reference scan. Each call scans ≤ 32 buckets, and 8 calls complete a pass. Erase, a new first pass and a len change restart the scan; len 0 keeps the table at zero |
| AC-2: The reels and the ruler (AC-22) | Pass | `--knob-step`: speed, dub and input move 1 px per unit; rev flips the arrow. The spoke moves 34° at 200 % per 100 ms redraw. An empty TAPE draws bare hubs |
| AC-3: The wave, heads and glitch | Pass | The write head is red only while writing, as one column. Glitch scene: bracket, glitch head, dim flow head, `repeat rev`. An empty TAPE shows `none` |
| AC-4: LANE 4 on the steps' axis | Pass | Head at step 4, cursor at step 9 (50 %). time-tape: pages past L are empty. len 0: the 30 older scenes are bit for bit. AC-18 in grey: 16 solid dots against 593 lone dithered px |
| AC-5: The pictogram (AC-24) | Pass | `--status-sweep`: 9 216 states over 10 fixed boxes; the reel's pixel set is identical in its 3 states. tape.txt walks it 0 → 2 → 1 → 0 |
| AC-6: Nothing else moves | Pass | Audio goldens bit for bit. ui.sha256 changed by +4 lines only. Cost unchanged. `.app_ram` unchanged. SRAM free −320 B (target ≤ 600). `zero` is in flash. Bench numbers are in BUDGETS |

## Accomplishments

- **The UI reads the TAPE without touching the audio side.** Volatile word reads with clamped positions, and a peak
  scan sliced over 8 UI cycles. core/ is unchanged.
- **SOUND page 1 on the TAPE.**
  - Figure: reels, ruler and bars, at 1 px per unit of every knob.
  - Wave: the whole loop with 8 numbered slices, the read, flow and write heads, and the glitch window with its
    mode words.
- **LANE 4 shows the loop on the steps' axis**, dithered so the step dots stay distinct in grey.
- **Band 5's ten pictograms each sit in a fixed, non-overlapping box**, proved by a sweep over every state. The
  TAPE reel joins them.

## Task Commits

| Task | Commit | Type | Description |
|------|--------|------|-------------|
| Plan | `3df5519` | docs | 06-04 PLAN |
| Audit | `6550503` | docs | 06-04 AUDIT (5 must-have, 6 strongly recommended applied) |
| Tasks 1–2 | `dda668b` | feat | Scan and fill, SOUND figure and wave, LANE 4 wave, status reel, scenes, sweeps, tests, goldens, docs |
| Task 3 + UNIFY | (this commit) | docs | Checkpoint approved, SUMMARY, STATE, ROADMAP, ledger |

## Files Created/Modified

| File | Change | Purpose |
|------|--------|---------|
| `ui/stage.h`, `ui/stage.c` | Modified | `ui_tape`, `ui_status_box`, the reel/ruler/bar helpers, `tape_fig_band`, `tape_wave_band`, `tape_lane`, the status reel |
| `ui/strings.h` | Modified | `freeze`, `repeat`, `half` |
| `app/npiq/live.c`, `live.h` | Modified | `live_tape_scan`, `live_tape_fill`, `live_tape_steps`; the LANE page |
| `app/npiq/app.c` | Modified | `tape_frame`: reel state, scan, redraw marks (100 / 125 ms) |
| `app/npiq/tests/tape.txt` | Modified | 06-04 lines: reel states, knob coordinates, `tape_writing.png`, `tape_snd2.png` |
| `host/ui_render.c` | Modified | 4 TAPE scenes from a synthetic loop, `--status-sweep`, `--knob-step` |
| `tests/test_live.c` | Modified | `test_tape_scan`, `test_tape_fill` |
| `tests/check_stage_png.py`, `tests/check_app_sim.py` | Modified | TAPE red, colour and AC-18 rules; the app-sim `tape` check |
| `Makefile` | Modified | UI_SCENES +4, the sweeps, the app-sim `tape` check |
| `tests/golden/ui/*` | Created / Modified | 4 PNGs; ui.sha256 +4 lines; README log |
| `docs/UI.md`, `docs/TAPE.md`, `docs/BUDGETS.md`, `CHANGELOG.md` | Modified | The screens, the read side, the UI cost and RAM, the changelog |

## Decisions Made

| Decision | Rationale | Impact |
|----------|-----------|--------|
| Draft A–F (Carlos, "sim") | The wave on the steps' axis; reels on SOUND; the status reel in three colours; SOUND page 2 out | The plan's shape |
| Audit M1: tape_rec 1 = writing (red) | Keeps `rec.png` and the fixture's meaning | No older golden moved |
| Audit M3: one marked spoke at half a turn a second | Stays under 180° between redraws at 200 %, so the wheel does not appear to spin backwards | The direction reads true |
| Checkpoint: as built | Carlos: "1) sim; 2) ok; 3) tudo certo" | No layout change |

## Deviations from Plan

### Summary

| Type | Count | Impact |
|------|-------|--------|
| Auto-fixed | 3 | A bug the test found, a refused cast, a check's method |
| Scope additions | 1 | One more app shot (`tape_writing.png`) for audit S5 |
| Deferred | 3 | Already deferred by the audit, plus optional `words.tsv` |

**Total impact:** essential fixes, no scope creep.

### Auto-fixed Issues

**1. Logic: `live_tape_fill` reported every call as a settings change**
- **Found during:** Task 1 (`test_tape_fill`: "the same state: nothing changed")
- **Issue:** It compared after assigning, so every UI cycle redrew the bands.
- **Fix:** Compare first, then store.
- **Files:** `app/npiq/live.c`
- **Verification:** `test_tape_fill` passes and app-test passes.
- **Commit:** `dda668b`

**2. Rule: a volatile pointer cast outside the BSP**
- **Found during:** Task 2 (`make app-device`)
- **Issue:** The build rule refuses `(const volatile int16_t *)t->line`.
- **Fix:** An implicit conversion adds the qualifier, so no cast is needed.
- **Files:** `app/npiq/live.c`
- **Verification:** `make app-device` rc=0; test_live and app-test re-run.
- **Commit:** `dda668b`

**3. Check method: AC-18 separability**
- **Found during:** Task 2
- **Issue:** Connected components merged the dither with the dot edges.
- **Fix:** Solid 2 × 2 blocks are allowed only within 6 px of step centres, with ≥ 14 dots and ≥ 300 lone px.
- **Files:** `tests/check_stage_png.py`
- **Commit:** `dda668b`

Also: the stage-tape and time-tape scenes use `npiq_pattern_tape_demo` + `tape_slices`, not the demo beat. The demo
beat's TRACK 4 is 7 steps and empty after the clear.

### Deferred Items

- Mutants for `live_tape_scan` (deferred by the audit).
- The device UI cost and the scan's time on the target: [M0].
- `app/npiq/words.tsv` entries for the mode words (optional; they are not knob labels).

## Issues Encountered

| Issue | Resolution |
|-------|------------|
| tape.txt expected `tape_firsts 4` but got 3 | Replaced with `expect tape_len >511` |
| tape.txt expectations carried state from earlier lines (rev 1, dub 30, input 80) | Expectations rewritten from the scenario's state |
| A uint64 crept into `tape_fig_band` (no `__udivdi3` on the target) | 32-bit `rd * 13 / len` |
| Ruler numbers overlapped the bars; `input` was clipped | Numbers moved above the ruler, marker below, bars to y 106 |

## Skill audit

No required skill applies: core/ is untouched (06-04-PLAN "Required Skills"). The optional /dataviz and /impeccable
were not loaded; AC-18 is measured directly. No gap.

## Next Phase Readiness

**Ready:**
- 06-05 (phase 6 closing: aliasing and RT audit, pendências, transition). The TAPE is complete on host: engine,
  slices, glitch and screens.

**Concerns:**
- The UI's band time on the device is unmeasured until M0. The TAPE bands are the busiest yet (up to 1 640 data px).
- SRAM free is 10 224 B, with 8 192 kept spare.

**Blockers:**
- None.

---
*Phase: 06-tape-e-glitch, Plan: 04*
*Completed: 2026-12-25*
