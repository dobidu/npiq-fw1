---
phase: 04-fm-cloud-e-desvio-de-tom
plan: 05
subsystem: tooling
tags: [emulator, fm1-emu, smoke-test, device-build]
requires:
  - phase: 02-04
    provides: app/npiq and its .fwsc (make app-device)
provides:
  - fm1-live pinned, reviewed and built outside the repo (tools/emu/fm1emu.sh)
  - make emu-smoke (non-gating) and tools/emu/check_emu_run.py
  - evidence that the device build boots, draws the STAGE and plays the host render
affects: [04-06, every plan touching app/ or platform/, M0]
tech-stack:
  added: [fm1-emu 0.6.0 (external, MIT, not vendored)]
  patterns: [third-party tools pinned by sha + lock hash, built and run under unshare -rn]
key-files:
  created: [tools/emu/fm1emu.sh, tools/emu/check_emu_run.py, docs/EMULATOR.md]
  modified: [Makefile, LICENSES/README.md, docs/M0-CHECKLIST.md, .paul/SPECIAL-FLOWS.md]
key-decisions:
  - "make emu-smoke kept, non-gating, run before closing any plan that changes app/ or platform/ (Carlos)"
duration: ~1h
completed: 2026-12-19T15:00-03:00
description: "fm1-emu recon: npiq.fwsc boots in the pinned emulator, STAGE pixel-identical to ui_render, sound = host render x master gain within 1 LSB; make emu-smoke kept as a non-gating hint"
type: Summary
about: "npiq FW-1"
---

# Phase 4 Plan 05: fm1-emu recon Summary

**The device build of npiq runs in fm1-emu: boots in 160 ms, its STAGE is pixel-identical to ui_render's, and
the 10 s after PLAY are the host render scaled by the master gain within 1 LSB. `make emu-smoke` reports this;
nothing gates on it.**

## Acceptance Criteria Results

| Criterion | Status | Notes |
|-----------|--------|-------|
| AC-1: pinned, reviewed, built outside the repo | Pass | sha 6aa02258, Cargo.lock 6801cd6f; review with file:line before the build; `--shot` path reaches no cpal/midir/minifb/tungstenite; built `--locked --offline` under `unshare -rn`; emulator tests 97 + 10 pass; LICENSES row |
| AC-2: control firmware boots | Pass | hello.fwsc: 5 s, 313 frames, non-blank, beep; run.txt recorded |
| AC-3: npiq boots, draws, sounds (measured) | Pass | boot 160 ms; 0/57 600 pixels differ before PLAY; playing frame 7 colours, 210 px changed; audio corr 1.0000, gain 0.7715, residual ≤ 1 LSB; ×5 real time; FM1_STRICT=1: no fault, same results, ×0.72 |
| AC-4: smoke run that never gates | Pass | thresholds and exit codes as AC-4; negative checks (silent, blank → 1; missing → 2); not called by any other target; never fetches/builds |
| AC-5: written down with its limits | Pass | docs/EMULATOR.md (what it cannot tell: cycles, clock, flash, panel, other scenes); M0-CHECKLIST "Hints, not criteria" |

## Accomplishments

- First look at the real pi32v2 binary before M0: band renderer, byte-swapped `lcd_blit`, font, audio
  interrupt, sequencer start by PLAY, all as on the host.
- A pinned, isolated, reproducible way to run third-party tooling (sha + lock hash, no network, run records).
- A cheap (~3 s) integration check that plans touching `app/` or `platform/` now run before they close.

## Task Commits

| Task | Commit | Description |
|------|--------|-------------|
| Plan / audit | `188d761`, `cd280b5` | plan; audit: 3 must-have + 6 strongly-recommended applied |
| Tasks 1–2 | `e5a472c` | fm1emu.sh, check_emu_run.py, emu-smoke, docs, evidence |
| Task 3 (checkpoint) | `6b44fca` | Carlos: option (a), rule in EMULATOR.md and SPECIAL-FLOWS.md |

## Files Created/Modified

| File | Change | Purpose |
|------|--------|---------|
| `tools/emu/fm1emu.sh` | Created | fetch / build / run / bin at the pin, refuses other HEAD, lock or local changes; `unshare -rn` + `timeout`; run.txt |
| `tools/emu/check_emu_run.py` | Created | boot, screen diff vs ui_render, audio RMS/peak/correlation; exit 0/1/2 |
| `Makefile` | Modified | `emu-smoke` (in .PHONY, called by nothing else) |
| `docs/EMULATOR.md` | Created | what, where, how, when to run, results, limits, never-used flags |
| `docs/M0-CHECKLIST.md` | Modified | "Hints, not criteria" section |
| `LICENSES/README.md` | Modified | fm1-emu row (MIT, external, not vendored, sha) |
| `.paul/SPECIAL-FLOWS.md` | Modified | emu-smoke rule for app/ and platform/ plans |
| `04-05-EVIDENCE.md`, `04-05-AUDIT.md` | Created | review, runs, hashes, deviations |

## Decisions Made

| Decision | Rationale | Impact |
|----------|-----------|--------|
| Keep `make emu-smoke`, non-gating, before closing app/platform plans (Carlos) | ~3 s, catches integration faults in the real binary | 04-06 and later app/platform plans add its output to EVIDENCE |

## Deviations from Plan

| # | Deviation | Impact |
|---|-----------|--------|
| D1 | First npiq run by hand before check_emu_run.py existed | none: thresholds were fixed in the plan at the audit and copied unchanged |
| D2 | hello rebuilt with `build.py app/hello` (no make target) | none; same bytes as before |
| D3 | Empty `build/core/`, `build/ui/` left by an early emu-smoke draft (safety check refused the glob rmdir) | none (gitignored, empty); Carlos may remove by hand |

Also: the hello run lacked `work/lcd.ppm` (fm1-live writes it under the cwd's `work/`); the script now creates it.

## Issues Encountered

| Issue | Resolution |
|-------|------------|
| `$(B)` empty at top level in the first emu-smoke draft | builds `build/gcc/ui_render` and `npiq_render` via a sub-make with `HCC=gcc` |
| `cmd \| sed` hid fm1-live's exit code | exit code taken directly; 124 → exit 3 |
| PIL not visible under `python3 -I` | check_emu_run.py reads PNG/PPM/WAV with numpy + zlib only |

## Next Phase Readiness

**Ready:** 04-06 (CLOUD in the engine and app) can check its device build with `make emu-smoke`.

**Concerns:**
- The emulator's cycle model is unvalidated: its speed and ISR share are never cost evidence.
- The 0.7715 master gain is the emulated volume pot; not investigated further.

**Blockers:** None. RAM code decision for the CLOUD (5 416 B vs 3 304 B free) moves to 04-06.

---
*Phase: 04-fm-cloud-e-desvio-de-tom, Plan: 05*
*Completed: 2026-12-19*
