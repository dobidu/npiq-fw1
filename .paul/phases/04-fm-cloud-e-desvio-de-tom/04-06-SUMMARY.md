---
phase: 04-fm-cloud-e-desvio-de-tom
plan: 06
subsystem: engine
tags: [cloud, engine, routing, golden, cost, ram-code, app]
requires:
  - phase: 04-03
    provides: the FM TRACK's routing (gate, ownership, pending offs, live cap) that the CLOUD now shares
  - phase: 04-04
    provides: the CLOUD voice and pool (core/voice/cloud.{h,c}, V = N = 2, waiver 948.0)
  - phase: 04-05
    provides: make emu-smoke (non-gating)
provides:
  - TRACK 2 plays the CLOUD pool (sequencer notes with a one-step gate, live notes from KEYS)
  - one note routing for FM and CLOUD (route_*, npiq_route per TRACK, event type npiq_vev)
  - golden cloud_beat 4ce52326; host/render.c --cloud-patch
  - make cost prints the CLOUD part and the whole instrument render at x2
  - NPIQ_CLOUD_RAM placement switch (XIP until M0)
affects: [04-07+, PITCH screen (RICOCHET rise), SOUND screen (patch in the pattern), M0 calibration]
tech-stack:
  added: []
  patterns:
    - "one routing per pitched TRACK (npiq_route), one shared event type (core/voice/vev.h)"
    - "a TRACK's calls out of npiq_render go through pools_* dispatchers so the KIT + SEQ figure carries none of them"
    - "code placement by one define in the app's unity unit; far calls marked with NPIQ_CLOUD_FAR"
key-files:
  created: [core/voice/vev.h, tests/test_engine_cloud.c, tests/mutate_engine_cloud.py, tests/golden/cloud_beat.sha256,
            app/npiq/tests/cloud.txt, app/npiq/tests/cloud_demo.txt]
  modified: [core/engine.{h,c}, core/npiq.h, core/util/hot.h, core/voice/{fm,cloud}.h, core/voice/cloud.c,
             host/render.c, tools/cost/render_cost.py, app/npiq/app.c, app/npiq/units/core_unit.c, app/npiq/fm1.toml,
             ui/strings.h, Makefile, docs/{CORE,CLOUD,BUDGETS,APP,CONTROLS}.md, CHANGELOG.md]
key-decisions:
  - "CLOUD pool in XIP until M0; no budget line moves (Carlos, 2026-12-19)"
  - "CLOUD_GLUE_MAX 84.0 accepted (Carlos, 2026-12-19)"
  - "whole render at x2 (5 061.3 vs 4 496) left to M0, with the TRACK lines"
duration: ~1 session
completed: 2026-12-19
description: "CLOUD on TRACK 2 through a routing shared with the FM; cloud_beat golden with every old golden unchanged; CLOUD pool 930.3 / code 84.0 at x2; CLOUD in XIP (RAM code 29 568 of 32 768) until M0"
type: Summary
about: "npiq FW-1"
---

# Phase 4 Plan 06: CLOUD in the engine and the app Summary

**TRACK 2 sounds. The CLOUD pool (V = N = 2) is played by the same note routing as the FM, with its own patches in
the app. Every earlier golden is unchanged, the new `cloud_beat` golden is the same on gcc and clang, and the pool
runs from XIP until M0.**

## Acceptance Criteria Results

| Criterion | Status | Notes |
|---|---|---|
| AC-1: CLOUD events at their exact sample | Pass | 40 random patterns, 3 359 events equal to the `npiq_seq_block` reference. ON before OFF at a sample; gate = 2 × ⌈½ step⌉; pending full → newest released, counted. Seed rule tested (play/stop/play bit-identical). |
| AC-2: live notes with ownership | Pass, with D3 | Key-down, key-up, stray key-up, retrigger, takeover and the cap of 3 a call all tested. FM and CLOUD owners stay apart. The 8 + 8 burst is taken in 3 calls interleaved and 5 grouped, none lost; take order is push order (D3). |
| AC-3: nothing silent changes; new golden | Pass | All unchanged on gcc and clang: d065e8d6, kit 8f882216, fm_beat 0e87274d, cloud_demo 03313963, 9 UI scenes, fm aeb52a04, cloud 981c5389. New: cloud_beat 4ce52326 at 7 block patterns. App default CLOUD OFF, existing app WAVs equal. |
| AC-4: render contract with CLOUD inside | Pass, with D4 | Worst case: at most 7 events a chunk (bound 12), 0 forced, 0 dropped. Stop releases the sequencer's notes as the FM's (D4); panic fades. Patch set at most once a call. RT review approved with S3. |
| AC-5: shared routing or a reason | Pass | Shared: fm_beat unchanged, FM engine code 142.3 → 138.9 (≤ `FM_GLUE_MAX`). |
| AC-6: cost and RAM stated | Pass | See the cost table below. |
| AC-7: heard in the simulator, seen in the emulator | Pass | `cloud.txt`: the simulator equals the core render. `demo-app` `cloud_patches.wav`, no clipping. `make emu-smoke` pass (hint). |
| AC-8: nothing regresses | Pass | Mutants caught: engine CLOUD 17/17, engine FM 18/18 (re-pointed), CLOUD voice 20/20. `make test`, `sanitize`, `target`, `app-test` and `check_budget_doc` all pass. |

Cost and RAM figures for AC-6 (`make cost`, at × 2):

| Figure | Value | Line |
|---|---|---|
| KIT + SEQ | 3 061.3 | 3 063 |
| CLOUD pool | 930.3 | waiver 948.0 |
| CLOUD code | 84.0 | `CLOUD_GLUE_MAX` |
| Whole render | 5 061.3 | 4 496: 113 %, printed only |
| RAM code, XIP | 29 568 | 32 768 |
| RAM code, CLOUD in RAM | 36 032 | 32 768 |
| `sizeof(npiq_engine)` | 19 976 | 24 576 |

## Task Commits

| Task | Commit | Description |
|---|---|---|
| Tasks 1–2: engine, golden, cost, RAM code, mutations, app | `863e891` | CLOUD on TRACK 2, shared routing, cloud_beat, app patches, RAM code measured |
| Task 3: checkpoint | `06e6b94` | CLOUD pool in XIP until M0, `CLOUD_GLUE_MAX` 84.0 accepted |

## Decisions Made

| Decision | Rationale | Impact |
|---|---|---|
| **xip**: the CLOUD pool in XIP until M0 (Carlos) | It fits with no line moved; free RAM is kept for TAPE, echo and reverb | M0 measures the XIP cache's misses on the CLOUD. If they matter, `NPIQ_CLOUD_RAM` 1 and the line goes up. |
| `CLOUD_GLUE_MAX` 84.0 accepted (Carlos) | The measured figure | `make cost` fails if it grows |
| The whole-render line is printed, not a gate | Each TRACK line is already decided at M0 | M0 decides |

## Deviations from Plan

| # | What | Impact |
|---|---|---|
| D1 | The event struct in `fm.h` and `cloud.h` became a typedef of `npiq_vev` | None: same layout and values; all hashes equal |
| D2 | KIT + SEQ 3 060.9 → 3 061.3, from register allocation | Within the line |
| D3 | Live take stays in push order; a waiting CLOUD note holds the notes behind it | Delay is bounded and tested; no note is lost |
| D4 | Stop releases only the sequencer's notes, as the FM's (AC-4 text said `all_off`) | Held keys are not cut; panic still uses `all_off` |
| D5 | `test_live_order` moved its queue-bound part to TRACK 3 | Test intent kept |
| D6 | Routing counters renamed (`fm_notes` → `fm_r.notes`, …) | Tests and app updated |
| D7 | `cloud.c` got far-call markers beyond `NPIQ_HOT`; `npiq_cloud_init` became `NPIQ_HOT` | Placement only; plain calls on the host and target cost build |
| D8 | New `NPIQ_CLOUD_FAR`, `NPIQ_CLOUD_RAM` switch and `fm1.toml ram_code_allow` | Both RAM code options build from one tree |
| D9 | `cloud.txt` added to `app-test`, `cloud_demo.txt` to `demo-app` | Same pattern as the FM's scripts |

Auto-fixed during APPLY:
- The first device build had a link error, "relocation truncated … `cl_voice_init`". Fixed by D7.
- A `FLUSH` macro clash in the unity build. Fixed with `#undef`.
- The voice mutation pattern for the filter envelope went stale after D7. Re-pointed; 20/20 again.

**Deferred:** `npiq_fm_patch_clamp` (UI, XIP) calls `npiq_pmod_cfg_clamp` (RAM) directly. It links today, but has the
same reach hazard as SEQ_RAM 2. Fix with `NPIQ_FAR` in the next plan that touches `fm.c`.

## Skill audit

Required skills: `/dsp-implementer` and `/rt-safety-reviewer` were invoked for Task 1 (core/). The RT review was
approved with S3: RT-06 fixed, RT-07 open for M0. `platform/` was untouched, so `/embedded-systems` was not
required. `/aliasing-auditor` is required at the close of phase 4; this plan adds no new waveform.

## Next Phase Readiness

**Ready:**
- KIT, FM and CLOUD all play in the engine and the app.
- A routing that a third pitched TRACK (TAPE) can reuse.
- Every cost figure is printed by `make cost`.

**Concerns:**
- The whole render at × 2 is 113 % of the ceiling. Each TRACK line is over until the M0 calibration.
- The CLOUD's XIP cache behaviour is unmeasured.
- RAM code has 3 200 B left.

**Blockers:** none for host work. Device steps stay [M0].

---
*Phase: 04-fm-cloud-e-desvio-de-tom, Plan: 06*
*Completed: 2026-12-19*
