---
phase: 07-persistencia-midi-e-acabamento
plan: 04
subsystem: core (start at a frame and a tick; the TAPE's USB source), app/npiq (clockin.c follower; app transport and USB route), ui (status band clock box, SOUND p2 source), tests, tools/cost
tags: [midi-clock, follower, least-squares, phase-lock, spp, usb-audio, uac, tape, crossfade, c99, mutation, budget]
requires:
  - phase: 07-persistencia-midi-e-acabamento
    provides: 07-03's render tap (clock pulse stamps), midi.c time line and parser, FA/FC handling, MIDI clock out
  - phase: 06-tape
    provides: 06-01's TAPE line and decimator (halfrate.h), 06-06's punch ramp rules
  - phase: 02-plataforma
    provides: fm1-base plat_usb_audio_in / plat_usb_audio_route / plat_usb_play_gain, USB-MIDI and TRS MIDI in
provides:
  - core npiq_render_start_at (transport start at any frame of a call) and npiq_seq_restart_at (start at a tick T, every TRACK on its step, phase and loop)
  - core TAPE source bus|usb: ext block for one render, 64-frame record crossfade, TRACK 4 monitor following the block
  - app/npiq/clockin.[ch]: F8 follower (least-squares tempo over 48 F8, P-only phase lock, ±4 % acquiring / ±0.5 % locked, 0.25 ms deadband), start at stamp + D (3 blocks), lost / relock, port rule, clamp
  - app transport with an external clock (FA, FB, FC, SPP over USB, PLAY ignored with F8, STOP always stops)
  - status band int / usb / trs with acquiring / locked / lost / ext states; SOUND p2 KNOB 1 TAPE source
  - NPIQ_TAPE_LEN 126 976 (248 KiB), 8 192 B freed (route 2 048 + 6 144 for 07-05)
affects: [07-05 (SETUP page, the SRAM freed by decision 7), 07-06 (RT of the new paths, demo), M0 (D's value, clock on the device with a DAW, USB audio route on the device), fm1-base (TRS system common, simulator CIN for F2)]
key-files:
  created: [app/npiq/clockin.c, app/npiq/clockin.h, app/npiq/tests/clockin.txt, app/npiq/tests/usbtape.txt, app/npiq/tests/usbroute.txt,
            tests/test_clockin.c, tests/test_start.c, tests/mutate_clockin.py, tests/mutate_start.py, tests/check_usb_route.py,
            tests/golden/ui/stage-clk-usb.png, tests/golden/ui/stage-clk-trs.png, tests/golden/ui/stage-clk-lost.png, tests/golden/ui/stage-clk-ext.png, tests/golden/ui/sound2-tape-usb.png]
  modified: [core/engine.c, core/engine.h, core/npiq.h, core/budget.h, core/seq/seq.c, core/seq/seq.h, core/tape/tape.c, core/tape/tape.h,
             app/npiq/app.c, app/npiq/app.h, app/npiq/midi.c, app/npiq/midi.h, app/npiq/live.c, app/npiq/live.h, app/npiq/fm1.toml, app/npiq/units/core_unit.c,
             ui/stage.c, ui/stage.h, ui/strings.h, host/ui_render.c, tests/test_core.c, tests/test_midi.c, tests/sizeof_engine.c, tests/mutate_tape.py,
             tools/cost/target_cost.py, tools/cost/test_target_cost.py, tools/cost/render_cost.py, tools/cost/midi_cost.py, Makefile,
             docs/CORE.md, docs/SEQ.md, docs/TAPE.md, docs/MIDI.md, docs/APP.md, docs/BUDGETS.md, docs/ALIASING.md, docs/CONTROLS.md, CHANGELOG.md]
key-decisions:
  - "Decisions 1-7 all (a) (Carlos, 2026-12-27): lock in the app, start at stamp + D (D = 3 blocks), lost keeps the tempo, STOP always stops / PLAY ignored with F8, SPP positions and FB starts from it, TAPE source bus|usb on SOUND p2 KNOB 1 monitored by TRACK 4, TAPE 248 KiB"
  - "Tempo from a least-squares line over the last 48 F8; the DLL was rejected (0.1-0.2 % wander under ±0.5 ms jitter)"
  - "TRACK 4's monitor follows the USB block, not the record crossfade (AC-8 finding: the platform swaps in one block)"
  - "Cost STOP, option a1 (Carlos): NPIQ_CYC_SEQ 240 -> 248, RESERVE 407 -> 405 (floor 8.2 %), UNALLOCATED 6 -> 0"
  - "fm1-base left pinned: SPP over TRS not followed in 1.0 (documented); a fork change or upstream report is Carlos's decision"
  - "Checkpoint approved (Carlos, 'aprovado'): EVIDENCE, the 5 UI PNGs, usbtape.wav and usbroute.wav, docs/MIDI.md Clock in and docs/TAPE.md Source"
patterns-established:
  - "XIP code reaching RAM code from the render goes through NPIQ_FAR (long-jump relocation on the target)"
  - "A path the platform switches in one block is switched in the same block by the app: follow the platform's signal (the block's presence), ramp only what the platform does not see"
  - "Errors of a follower are measured against the simulated sample clock's truth, never against the time line the follower itself uses"
  - "The cost model joins the FPU's 4-byte ops (second halfword) so objdump's unknown halves are not read as calls"
  - "App-level audio hand-overs are checked end to end by a WAV checker (level per part, dips, 2nd difference) that fails the old design"
duration: ~3h40 (plan decisions to checkpoint)
started: 2026-12-27T00:58:40-03:00
completed: 2026-12-27T04:38:16-03:00
description: "MIDI clock in (USB/TRS) followed in tempo and phase, start at any frame and tick, and the TAPE recording the computer's USB audio with a seamless route hand-over"
type: Summary
about: "npiq FW-1"
---

# Phase 7 Plan 04: external clock and USB audio into the TAPE Summary

**The FM-1 follows an external MIDI clock (USB or TRS) in tempo and phase (64 bars at 124 BPM, worst 0.755 ms, mean
0.017 ms), starts at any frame and tick, shows the clock on the status band, and the TAPE records the computer's USB
audio through the bus's own decimator, with the route hand-over seamless at the master.**

## Performance

| Metric | Value |
|--------|-------|
| Duration | ~3h40 (decisions to checkpoint) |
| Started | 2026-12-27T00:58:40-03:00 |
| Completed | 2026-12-27T04:38:16-03:00 |
| Tasks | 3 auto + 1 human-verify checkpoint (approved) |
| Files | 15 created, ~40 modified |

## Acceptance Criteria Results

| Criterion | Status | Notes |
|-----------|--------|-------|
| AC-1: Start at a frame, nothing else moves | Pass | every f of 256 / 64 / 7-frame calls bit for bit; start at tick T = run from 0; every audio golden byte-identical (test_start 1 605 checks) |
| AC-2: Tempo follows | Pass | 0.015 / 0.032 / 0.047 % at 40 / 120 / 300 BPM; step 0.025 % after 2 beats; 30 s ramp 0.060 % against the tempo one beat back (deviation 1) |
| AC-3: Phase holds a constant offset | Pass | worst 0.755 ms, mean 0.017 ms, drift 0.045 ms over 64 bars, measured against the simulated sample clock |
| AC-3b: The lock does not wobble | Pass | 8.5 writes a bar, ECHO target spread 0.307 % (≤ 0.5 %) |
| AC-4: Transport | Pass with a limit | FA gaps 0 / ½ / 1 period same phase; table in clockin.txt; SPP over USB read (test_midi, test_clockin); SPP over TRS not followed (deviation 9) |
| AC-5: Lost clock and ports | Pass | lost after 3 pulses, tempo kept, relock without a jump; first port rules; clamp counted |
| AC-6: The status band says the clock | Pass | 5 new UI goldens; the 36 old ones byte-identical |
| AC-7: The TAPE records the computer | Pass | usbtape.txt; usb line = bus path at 1–19 kHz (06-01 R1/R2); full scale stays finite; block never read after its render |
| AC-8: Source switch and silence | Pass (design changed) | record step 297 (≤ 512); master −15.05 dBFS in all three parts, 2nd difference 167 = the sine's own; old design failed (7 dips, 8 126) |
| AC-9: Nothing else moves | Pass | test (gcc, clang), sanitize, ui-rules, cost, app-test, app-device; SRAM free 12 464 (spare 8 192); budget lines moved only with Carlos (a1) |

## Accomplishments

- `npiq_render_start_at` / `npiq_seq_restart_at`: the transport starts on the exact sample and tick an external
  clock asks for, bit-identical to a block-boundary start shifted.
- `clockin.c`: a follower that holds phase within 1 ms over 64 bars against a ±100 ppm, drifting sender with ±0.5 ms
  stamp jitter, without wobbling the tempo-synced ECHO.
- The TAPE records the computer's USB audio through the same decimator as the bus; TRACK 4 monitors it through its
  strip, and the master never dips or steps when the route changes.

Skill audit: all required skills invoked ✓ (/dsp-implementer and /rt-safety-reviewer for core/, /aliasing-auditor
for the USB source; platform/ untouched, so /embedded-systems not needed).

## Task Commits

| Task | Commit | Type | Description |
|------|--------|------|-------------|
| Golden prediction | `439a811` | test | every golden byte-identical, decision 7 included |
| Task 1: core | `27f9aa4` | feat | start at a frame and a tick, the TAPE's USB source |
| Tasks 2-3: follower and app | `f3cd026` | feat | the MIDI clock follower and the app's USB source |
| State at checkpoint | `7de5741` | docs | APPLY at the checkpoint |

## Decisions Made

| Decision | Rationale | Impact |
|----------|-----------|--------|
| Decisions 1–7 all (a) | Carlos, at planning | lock in app, D = 3 blocks [M0], TAPE 248 KiB |
| Line fit, not DLL | DLL wandered 0.1–0.2 % under jitter, failing AC-2/AC-3b | ramp lags by the window (0.80 % against now) |
| Monitor follows the block | platform swaps after-app playback in one block | seamless master; record keeps its 64-frame ramp |
| Budget a1 | KIT+SEQ 3 069.1 over its 3 063 line | SEQ 248, RESERVE 405 (8.2 %), UNALLOCATED 0 — no unallocated cycles left |
| fm1-base untouched | pinned (HANDOFF §1) | SPP over TRS not in 1.0 |

## Deviations from Plan

### Summary

| Type | Count | Impact |
|------|-------|--------|
| Design changes | 4 (line fit, P-only lock, own time line, monitor follows block) | ACs held; AC-8 met only after the change |
| Auto-fixed | 5 (stale start_tick, NPIQ_FAR long jumps, volatile cast, FPU halfword in cost tool, restart_at trips) | essential |
| Scope limits | 2 (no FB/SPP out; SPP over TRS) | documented in docs/MIDI.md "Not in 1.0" |
| Budget | 1 (a1, Carlos) | reserve floor 8.3 → 8.2 % |

**Total impact:** essential fixes and one design correction found by measurement; no scope creep. Full list:
07-04-EVIDENCE.md "Deviations" 1–9.

### Auto-fixed Issues

1. **Stale `start_tick`** — a start at a tick while playing left it for the next PLAY; `take_transport` clears it (test + mutant). Commit 27f9aa4.
2. **Long-jump relocation** (`R_PI32V2_LONG_JUMP_23M2`) from XIP to `npiq_render` / `npiq_seq_restart` — `NPIQ_FAR`. Commit 27f9aa4.
3. **Volatile cast outside the BSP** in `clockin_init` — static const zero copy. Commit f3cd026.
4. **Cost tool read the FPU's second halfword as `call r0`** — parser joins the halves; HEAD's report byte-identical. Commit 27f9aa4.
5. **`npiq_seq_restart_at` loop** — `--trips npiq_seq_restart_at=4`; `tape_rec_mono` out of line and modelled. Commits 27f9aa4 / f3cd026.

### Deferred Items

- SPP over TRS: fm1-base's TRS parser drops system common; simulator packs F2 as CIN 15. Fork change or upstream report — Carlos's decision.
- Start offset D's final value, clock with a DAW, USB audio route on the device — [M0].
- RT-01 [S3] `play_req` second writer — documented (docs/CORE.md); revisit in 07-06's RT closing.

## Issues Encountered

| Issue | Resolution |
|-------|------------|
| KIT+SEQ cost over its line (3 069.1 / 3 063) | STOP; Carlos chose (a), which broke the 8.3 % reserve floor; asked again, a1 applied |
| `restart_at` division rewrite cost more (1 520 vs 776) | reverted to ceil/mod |
| AC-8 dips and silence at the route hand-over | monitor follows the block; usbroute.txt + check_usb_route.py fail the old design |
| Mutant "src: no crossfade" survived | test_rec_xf added |

## Next Phase Readiness

**Ready:**
- 07-05 (finishing touches, SETUP): 6 144 B of the 8 192 freed by decision 7 wait for it; SRAM free 12 464.
- Clock source and lock state exposed for the SETUP page and the LEDs.

**Concerns:**
- CPU: NPIQ_CYC_UNALLOCATED 0 and reserve at 8.2 %; KIT+SEQ 3 069.1 of 3 071; any new audio-thread cost in 07-05 needs Carlos.
- `.app_ram` 46 064 of 46 080 (16 B), engine 24 572 of 24 576 (4 B): RAM code and the engine struct are full.

**Blockers:** None.

---
*Phase: 07-persistencia-midi-e-acabamento, Plan: 04*
*Completed: 2026-12-27*
