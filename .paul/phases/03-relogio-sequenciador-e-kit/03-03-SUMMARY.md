---
phase: 03-relogio-sequenciador-e-kit
plan: 03
subsystem: core, app
tags: [engine, handover, transport, stage, lanes, kit, cost, budgets]
requires:
  - phase: 03-relogio-sequenciador-e-kit
    provides: core/clock, core/seq (03-01), core/voice/kit and RICOCHET (03-02), host/seq_render
  - phase: 02-esqueleto-host-first
    provides: core/engine probe mode, ui/ STAGE, app/npiq on fm1-base's simulator, make cost
provides:
  - npiq_pattern (a TRACK's edit state + KIT and RICOCHET settings), two in the engine, swapped at a block boundary
  - npiq_render instrument mode: sequencer -> KIT voice by voice -> output stage; probe mode kept
  - the UI side: npiq_edit_begin/publish/sync/view (EDITABLE/PENDING/STALE), npiq_transport, npiq_panic, npiq_set_bpm
  - core/seq/demo.c (the "beat" pattern, shared by host/seq_render and the app's boot)
  - app/npiq/live.c (pattern -> STAGE view model), LANE cursor in ui/
  - tests/test_engine.c, tests/test_live.c, simulator scripts (stage, audio, controls), make demo-app
  - tools/cost/render_cost.py; target_cost.py fixed callees, call bounds, costliest path, conditional tail calls
affects: [03-04 (TIME, KEYS/STEPS, locks, recording build on the handover), phase 4 (FM 230 and CLOUD 170 cycles), 03-05 [M0] (cost calibration; the render is at 100 % of its lines x 2)]
key-decisions:
  - "Pattern handover: two patterns, published/ack/live words, no lock and no copy in the render (RT-01 closed)"
  - "Panic = silence requested by a word, a 32-sample fade in the render; never a re-init under the interrupt"
  - "KIT rendered voice by voice, cut only at its own hits; same sound bit for bit (Carlos's choice b)"
  - "CPU lines moved: KIT 2 460 -> 2 640, FM 320 -> 230, CLOUD 260 -> 170 (Carlos)"
patterns-established:
  - "UI -> render state goes only through the pattern handover; one writer per volatile word"
  - "RAM code calls only RAM code: hot helpers inline or NPIQ_HOT; tools/ramcode.py checks it"
  - "Audio-path dispatch as if chains or direct calls, never switch jump tables (the cost tool must walk it)"
  - "A render's cost is composed per part (render_cost.py), each part a function estimated on its own"
duration: ~4h, 2026-12-12 21:29 to 2026-12-13 01:20
started: 2026-12-12T21:29:00-03:00
completed: 2026-12-13T01:20:00-03:00
description: "The app plays in the simulator: engine renders sequencer + KIT from a pattern handed over at a block boundary, PLAY and STAGE knobs edit it, LANES drawn live from it; render cost 2 967 of 2 980 cycles (x2) after a per-voice KIT and a line move"
type: Summary
about: "npiq FW-1"
---

# Phase 3 Plan 03: the app plays — Summary

**TIME DEVIATION is now something you play.** In fm1-base's host simulator:
- **Sound:** `npiq_render` runs the sequencer and the KIT from a pattern. 10 s of the demo beat equal the
  sequencer + KIT reference bit for bit, and hash to the KIT golden `8f882216` in every block size, on gcc and
  clang.
- **Handover (RT-01):** the UI edits one pattern, publishes it, and the render takes it at the next block. There
  is no lock and no copy in the render.
- **Controls:** PLAY starts and stops it. The STAGE's knobs (DRAG, JITTER, length, div) edit the focus TRACK,
  and the change is heard at the next block.
- **LANES:** drawn from the pattern itself, with a cursor at each playhead. Every dot sits at the DEVIATION its
  sound has (107 hits checked).
- **Carlos played it and approved** (2026-12-13).

## Performance

| Metric | Value |
|---|---|
| Duration | ~4 h |
| Tasks | 3 completed + 1 checkpoint (approved) |
| Files changed | 55 (+3 621 / −470), code, tests, tools and docs |

## Acceptance Criteria Results

| Criterion | Status | Notes |
|---|---|---|
| AC-1: the engine plays the pattern | Pass | = reference in 7 block patterns; = KIT golden in 7 block sizes, both compilers; probe golden unchanged; TRACKS 1–3 sequenced and silent |
| AC-2: transport | Pass | start from step 0 at the next block, two starts sound the same; play request is a level; stop lets voices ring, same output in every block size |
| AC-3: the pattern handover (RT-01) | Pass | EDITABLE/PENDING/STALE with each refusal tested; interleaving test; swap vs lookahead queue bounded (a step + a chunk); shape changes |
| AC-4: STAGE controls edit the pattern | Pass | simulator controls script: DRAG +10 → `kit_dev0` 441, +25 → 1 103; ten detents = +10; PLAY off/on; dropped 0 |
| AC-5: LANES from the pattern | Pass | `test_live`: dots, halo, RICOCHET series, fill, paging, cursor; dot = sound for 107 hits; reference PNGs unchanged |
| AC-6: RT rules, cost and RAM | Pass | RT review approved with S3; `make cost` 2 967 of 2 980 (× 2) after the line move (D18); engine 12 392 B; RAM code 17 304 B of 24 576 |
| AC-7: Carlos plays it | Pass | approved at the checkpoint with `make demo-app` (play.wav and 7 STAGE shots) |

## Verification

Final run on 2026-12-13 (all in 03-03-EVIDENCE.md):

| Command | Result |
|---|---|
| `make test` | 0. Test checks, failures (each on gcc and on clang): core 69/0, ui 84/0, seq 115/0, kit 26/0, engine 137/0, live 31/0. Goldens d065e8d6, 8f882216 and the 5 UI PNGs unchanged. Simulator stage, audio and controls checks pass |
| `make sanitize` | 0 |
| `make target` | 0; `sizeof(npiq_engine)` 12 392 B |
| `make app-device` | 0. RAM code 17 304 B in 26 functions. Built, **not installed** |
| `make cost` | 0. Sequencer 109 a frame (99 % of 220). KIT 1 181 (89 % of 2 640). Whole render 1 484, × 2 = 2 967 = 100 % of 2 980 |
| tools/cost unittest | 17 tests ok |
| Mutations | 12, all caught (table in the evidence) |

## Accomplishments

- RT-01, open since 03-01, is closed: every setting reaches the render only through the handover.
- The RT review found a real S1, RT-05: `app_panic` re-initialised the engine while the audio interrupt could
  still run it. It is now a requested silence with a 32-sample fade.
- `make cost` can now estimate a render built from parts: fixed callee costs, call bounds, costliest path on
  loop-free callees, and conditional tail calls.
- The KIT's render got cheaper without changing a bit of output:
  - each voice is cut only at its own hits;
  - each voice is its own function;
  - result: 1 731 → 1 484 cycles a frame.

## Task Commits

| Task | Commit | Description |
|---|---|---|
| Plan, audit | `b78115e`, `3511b1e` | plan; enterprise audit (4 must-have, 5 strongly recommended) |
| Task 1 | `f222f8e` | pattern, handover and instrument render in core/ |
| Task 2 | `60b793d` | the app plays; LANES live from the pattern |
| Task 3 | `ebe674a`, `730d9f8`, `011173a` | make cost for the render; RT fixes (panic, volatile bpm); docs, evidence, make demo-app |
| Checkpoint follow-up | `64c54b9` | KIT voice by voice; CPU lines moved (RT-07) |

## Decisions Made

| Decision | Rationale | Impact |
|---|---|---|
| Budget option (b) (Carlos, at the checkpoint) | The render was 110 % of its lines. Make it cheaper first, then move the rest | KIT 2 640, FM 230, CLOUD 170. Phase 4 plans FM and CLOUD voices against the smaller lines. The M0 calibration may give cycles back |
| Panic means silence, not reset to the boot pattern | A re-init under the interrupt is unsafe (RT-05) | `app_panic` keeps the patterns |
| The KIT's noise is reseeded at each start | Two starts must sound the same (AC-2) | demo and tests repeatable |

## Deviations from Plan

D1–D19 are in 03-03-EVIDENCE.md, each with its reason. They are additions and refactors, with no scope added
outside the plan. The ones that matter next:
- **D11, D17 (KIT render):** the engine cuts the KIT only at KIT events, now voice by voice. TRACKS 1–3 make no
  sound yet; when they do (03-05, phase 4), each TRACK's render takes its own events the same way.
- **D13 (panic):** `npiq_panic` and `npiq_kit_silence` added.
- **D14 (cost tool):** `tools/cost` changed shape: `render_cost.py`, with fixed callees and call bounds.
- **D15 (RAM code):** RAM code may not call flash code and the reverse. Helpers on the audio path are inline
  or NPIQ_HOT.
- **D18 (CPU lines):** KIT + 180, FM − 90, CLOUD − 90.

## Issues Encountered

| Issue | Resolution |
|---|---|
| RT-05 [S1]: `app_panic` re-initialised the engine under the audio interrupt | `npiq_panic`: requested by a word, fade in the render; `test_panic` |
| RT-06 [S3]: `bpm_pending` read twice and not volatile | volatile, read once a block |
| RT-07 [S2]: render 110 % of its lines × 2 | (b): per-voice render (1 544 → 1 484 a frame), then the line move; 100 % |
| `npiq_kit_trigger` was a `switch` jump table the cost tool can't follow | if chain; `npiq_kit_hit` 448 cycles, costliest path |
| Device link "relocation truncated" (flash ↔ RAM code calls) | inline or NPIQ_HOT helpers |
| A shared function per kind of voice was 6–8 % slower a frame | one function per voice, no inner chunk loop |

## Skill Audit

| Expected | Invoked | Notes |
|---|---|---|
| /dsp-implementer (required) | ○ | **gap**: not loaded in 03-03 (last in 03-02). Its checks were done anyway: block-size independence 1…4 096 and random, n = 0, silence when stopped, golden equality, no allocation (symbol checks). Recorded in STATE.md |
| /rt-safety-reviewer (required) | ✓ | report in the evidence: approved with S3; RT-05 S1 and RT-06 found and fixed, RT-07 closed |
| /embedded-systems (conditional) | – | `platform/` not touched |
| /impeccable, /dataviz (optional) | – | not run; LANE states follow HANDOFF §5.5 and the 02-03 references |

## Deferred

- **Thin CPU margin:** the render is at 100 % of its lines × 2 (2 967 of 2 980). The estimate is a model; the
  M0 calibration (`C0_TL_CKCNT`, 03-05) decides whether lines move back.
- **Choke over-count:** the choke is counted 8 × 5 a block (~600 cycles over). A tighter per-call-site bound
  would give it back; not needed now.
- **Host-only dispatch:** `npiq_kit_render_voice` keeps an `if` chain that compiles to a jump table. It is
  host and tests only, never on the audio path.
- **Carried from earlier plans:**
  - FTZ on pi32v2 unverified;
  - the hats' FM aliasing;
  - CI (`make test` target);
  - the final `id_prefix`.

## Next Phase Readiness

**Ready:**
- An engine that plays one pattern per TRACK, with a lock-free handover from the UI.
- A STAGE that edits and shows the pattern live.
- A cost tool that composes a render.

**Concerns:**
- FM 230 and CLOUD 170 (× 2) buy less than one FM voice and fewer than 4 CLOUD voices. Phase 4 must plan
  against those lines, or wait for M0 calibration.
- No headroom left in the instrument render's lines.

**Blockers:**
- None for 03-04 (host).
- 02-05 and 03-05 [M0] wait for Carlos to open M0.

---
*Phase: 03-relogio-sequenciador-e-kit, Plan: 03*
*Completed: 2026-12-13*
