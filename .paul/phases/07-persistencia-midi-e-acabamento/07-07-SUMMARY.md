---
phase: 07-persistencia-midi-e-acabamento
plan: 07
subsystem: app/npiq (KEYS key-up wait, the erase gate, D1), tests (mutation scripts), docs (acceptance status), Makefile (demo-phase7)
tags: [phase-close, rt-review, keys, live-queue, flash-erase, mutation, demo, c99]
requires:
  - phase: 07-persistencia-midi-e-acabamento
    provides: 07-02 slots_frame and the stopped-and-settled write; 07-03 mid.off_wait (the pattern reused); 07-05 and 07-06 paths (reviewed)
provides:
  - up_wait, keys_push, keys_up_retry: no KEYS note hangs on a full live queue (RT-03 of 07-02)
  - notes_owed: no settings or slot erase while a MIDI in note is held, an off is owed or a key-up waits (review RT-01 [S2])
  - D1: a failed settings write is said (fail), retried at the next leave
  - LIVE_PUSH: the script's queue gate covers the panel; host probes keys_up_wait, edit_unit
  - tests/mutate_close7.py (11); mix, scope, wear, layers scripts up to date; 22 scripts, 797 mutants, all caught
  - docs/ACCEPTANCE-STATUS.md; make demo-phase7
affects: [phase 8 (RT-03 / RT-04 S3 of the review, SEL + PRESETS, final audits), M0 (the phase 7 device list)]
key-files:
  created: [app/npiq/tests/keysup.txt, app/npiq/tests/demo7.txt, tests/mutate_close7.py, docs/ACCEPTANCE-STATUS.md]
  modified: [app/npiq/app.c, app/npiq/tests/setup.txt, tests/mutate_mix.py, tests/mutate_scope.py, tests/mutate_wear.py,
             tests/mutate_layers.py, Makefile, docs/APP.md, docs/ALIASING.md, docs/BUDGETS.md, CHANGELOG.md]
key-decisions:
  - "Draft approved with every recommendation (Carlos 2026-12-28): RT-03 (a) app-side wait, D1 (a), SEL + PRESETS to phase 8, no new aliasing measurement, no budget line moves"
  - "Review RT-01 (S2) and RT-02 (S3) fixed in the app; RT-03 and RT-04 (S3) open for phase 8"
  - "Checkpoint approved (Carlos 2026-12-28, \"vamos seguir\")"
patterns-established:
  - "A live-queue refusal that would hang a note is kept as a bitset and retried at the head of the next frame, stopping at the first refusal"
  - "The flash erase gate counts every note the app still owes (held, owed off, waiting key-up), not only the transport and the keys"
  - "A phase close runs every mutation script on the final tree; a stale pattern is the script's error and is fixed there"
duration: 1 session
completed: 2026-12-28
description: "Phase 7 closed on the host: no hanging KEYS note, no erase under a held MIDI note, a failed settings write said, RT review approved with S3, 797 mutants caught, the AC table and the phase demo"
type: Summary
---

# 07-07 Summary — phase 7 close (host)

## Acceptance criteria

| AC | Result | Evidence |
|----|--------|----------|
| AC-1 No KEYS note hangs (RT-03) | ✓ | keysup.txt: two keys, leaving KEYS, the retrigger, a load, CLOUD |
| AC-2 Failed settings write said (D1) | ✓ | setup.txt: `save_rc -5`, `edit_unit 155`, written at the next leave |
| AC-3 RT review | ✓ | approved with S3; RT-01 [S2] fixed with a test, RT-02 fixed, RT-03 and RT-04 [S3] for phase 8 |
| AC-4 Mutants and checks | ✓ | 22 scripts, 797 mutants, all caught. gcc, clang, sanitize, cost, ui-rules, app-test and app-device pass; emu-smoke passes (a hint) |
| AC-5 Acceptance table | ✓ | docs/ACCEPTANCE-STATUS.md |
| AC-6 Phase demo | ✓ | build/demo-phase7, checkpoint approved |

`core/` and `platform/` have no diff, and no golden changed.

**Size:**
- `.data` + `.bss` grew +32 B (the line). SRAM free is 12 352 B, with 8 192 kept spare.
- `.app_ram` is 46 064, unchanged.
- The image is 285 172 B.

## Deviations

1. **Out of the plan: the RT-01 [S2] fix.** It came from the review, as AC-3 allows. It added `notes_owed()` to the
   erase gate, +64 B of code, with a `setup.txt` block and a mutant.
2. **RT-02 [S3] fixed without a mutant.** The case needs the render to drain the queue between the retry and
   `midi_in_frame` in the same frame, so no script reaches it. It is recorded in EVIDENCE.
3. **The retrigger clear in `keys_push` has no mutant.** The retry runs before `keys_press`, so in a script a refused
   retry always means a refused note-on as well. The line is kept as defence.
4. **Four mutation scripts had stale patterns from 07-03, 07-04 and 07-06.** These were mix, scope, wear and layers.
   They were fixed in the scripts, with the mutants unchanged. They had been reporting errors, not misses, since
   those plans.
5. **demo7.txt uses a SAVE tap on slot 1 and a load of slot 1**, not a copy to slot 2.
6. **The PNGs are rendered by `ui_render` scenes**, not taken from simulator shots. The app-test shots are already
   compared with these scenes.

## Deferred

- **RT-03 [S3]:** clock int turned on does not cancel an FA start already published. For phase 8.
- **RT-04 [S3]:** midi off cleared while playing sends no FA before the F8s. For phase 8.
- **SEL + PRESETS:** its meaning stays open, for phase 8.
- **[M0]:** see "Phase 7 device list" in STATE and ROADMAP.

## Skill audit

| Skill | Status | Note |
|-------|--------|------|
| /rt-safety-reviewer | ✓ | Run by an agent on a HEAD snapshot. Verdict: approved with S3 |
| /dsp-implementer | — | Not required: core/ unchanged |
| /embedded-systems | — | Not required: platform/ unchanged |

## Next phase readiness

**Ready:** phase 8 (hardening and 1.0) on the host, or the M0 opening.

The device package is built and not installed: `app/npiq/build/npiq.fwsc`, 616 895 B.

**Concerns:**
- `.app_ram` has 16 B left.
- The FM and CLOUD cost lines are over and are decided at M0.

**Blockers:** M0 is held. Installing anything on the FM-1 waits for Carlos to open it (`docs/M0-ROUNDTRIP.md`).
