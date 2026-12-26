---
phase: 07-persistencia-midi-e-acabamento
plan: 02
subsystem: app/npiq (slots, SAVE LAYER, undo, boot load, OBJ_TUNING), app/npiq/project (format v1), core/seq (sanitize), tests (NOR model)
tags: [persistence, project-format, versioning, sanitize, flash, power-cut, undo, layer, c99, mutation]
requires:
  - phase: 07-persistencia-midi-e-acabamento
    provides: 07-01's npiq_scene (44 B, version byte), the app's scn[2] / morph and their handover
  - phase: 02-plataforma
    provides: fm1-base plat_file_* A/B files (companion = true), docs/FLASH-MAP.md PROJ0..7 and OBJ_TUNING
provides:
  - project format v1.0 (docs/PROJECT-FORMAT.md): pattern, SCENES A/B, morph, tempo in tagged sections; layout word 0x1993CD7B; frozen tests/golden/project_v1.bin
  - core/seq/sanitize.[ch]: npiq_pattern_sanitize / npiq_scene_sanitize (every field into its setter's range)
  - app: 8 slots, SAVE tap / SAVE LAYER (load, copy) / undo-redo, boot into the current slot, user TUNINGs kept, locked slots, nothing written while playing
  - tests: test_sanitize, test_project, test_project_flash (fm1-base's own file code on a NOR model of both flash parts, a cut at every micro-operation), save.txt, save_cut.txt, mutate_project.py 76/76
affects: [07-03 (program change to slots: none yet), 07-05 (tempo control replaces the host's "bpm N"; LAYER legend; RT-03), M0 (first real flash write, both parts; erase stall on tails)]
key-files:
  created: [core/seq/sanitize.c, core/seq/sanitize.h, app/npiq/project.c, app/npiq/project.h, app/npiq/project_layout.h,
            tests/test_sanitize.c, tests/test_project.c, tests/test_project_flash.c, tests/flash_nor.c, tests/flash_nor.h,
            tests/mutate_project.py, tests/golden/project_v1.bin, tests/golden/project_v1.sha256,
            app/npiq/tests/save.txt, app/npiq/tests/save_cut.txt, docs/PROJECT-FORMAT.md]
  modified: [core/seq/seq.c, core/voice/kit.[ch], app/npiq/app.c, app/npiq/app.h, app/npiq/units/*.c, ui/strings.h,
             tests/sizeof_engine.c, tests/mutate_*.py, Makefile, docs/APP.md, docs/CONTROLS.md, docs/FLASH-MAP.md, CHANGELOG.md]
key-decisions:
  - "Decisions 1-6 all (a) (Carlos, 2026-12-26): project = pattern + SCENES + morph + tempo; SAVE LAYER keys; one RAM undo; save waits for STOP; load at once; companion read only"
  - "The undo's pattern reuses boot_pat (dead after npiq_init_instrument): the plan missed fm1-base's 8 KiB SRAM spare; no budget line moved, SRAM free 9 520 B"
  - "RT review RT-01: an erase waits for 500 ms stopped with no KEYS note, one erase a frame, the slot written 2 s after its last change"
  - "Checkpoint approved (Carlos, 'aprovado'): EVIDENCE, the PNGs, docs/PROJECT-FORMAT.md as the format the first release freezes"
patterns-established:
  - "A file from flash is trusted only after a whole-file check (nothing written on refusal) and sanitize of every index and count"
  - "The layout a file stores is pinned value by value and hashed; any change is a new major version"
  - "Zeroing an array in core/: a volatile pointer to the element (as seq.c), no cast, so clang makes no memset"
  - "A test of flash code compiles the platform's own source over a model, never a copy of it"
duration: ~1 day
started: 2026-12-26T17:00:00-03:00
completed: 2026-12-26T23:30:00-03:00
description: "Versioned projects in 8 slots (pattern, SCENES, morph, tempo) on fm1-base A/B files: SAVE, SAVE LAYER load/copy, one-step undo/redo, TUNINGs kept, a power cut at any point keeps the old copy on both flash parts; every audio golden byte-identical"
type: Summary
about: "npiq FW-1"
---

# Phase 7 Plan 02: Save / load of versioned projects — Summary

**Projects now survive a power-off on the host. The pattern, the SCENES A/B, the morph and the tempo go into 8
slots, versioned from the first save. SAVE saves, SAVE held is a LAYER (load and copy), and letting it go late
undoes one gesture. A power cut at any point of a save keeps the old copy whole, on both flash parts.**

## Performance

| Metric | Value |
|--------|-------|
| Duration | ~1 day (plan, audit, apply) |
| Tasks | 2 auto + 1 checkpoint, all done |
| Commits | 7695e55 (prediction), 99dd88f (Task 1), c0672f1 (Task 2), 7245d8d (state) |

## Acceptance Criteria Results

| Criterion | Status | Notes |
|-----------|--------|-------|
| AC-1: Round trip exact | Pass | Demos, fixtures and 200 random valid projects come back byte-identical. The bytes are deterministic, the same on gcc and clang. |
| AC-2: Bad file refused or made safe | Pass | Every truncation is refused as SHORT with the state untouched. A wrong magic, newer or zero major, layout word, head or pattern size is refused by name. Unknown sections are skipped and missing ones filled. Random patterns are sanitized in range and idempotently. Under ASan and UBSan, 1 000 random sanitized patterns × 256 blocks are clean. The index and count list is in EVIDENCE. |
| AC-2b: Format frozen per version | Pass | The layout word 0x1993CD7B (334 values) is pinned and checked by the gcc, clang and target builds. `project_v1.bin` decodes and re-encodes byte for byte. Equal fields give equal bytes (lock_clear zeroes the freed slot). |
| AC-3: Save survives power, both parts | Pass | fm1-base's `plat_file_*` was compiled unchanged over the NOR model. A cut after every micro-operation (205 per save on the Puya, 190 on the UC25HQ80), with torn and untorn bytes, always leaves the old or the new project: 0 bad. Both JEDEC IDs are taken and another is refused. The app's CRC equals `cp_crc`. |
| AC-4: App saves, loads, boots last slot | Pass | `save.txt`: save then power gives the same project. Load and copy work through the LAYER. An empty slot loads the demo. Keys under the LAYER are inert. Tap vs hold is split at 300 ms. A load drops pending edits and waits for the edit copy. A failed write is reported with the slot and the state kept. |
| AC-4b: No flash write while playing | Pass | While playing, the counters for the store and the files do not move. One save can be pending, bound to its slot. A load or a copy meanwhile is refused (`busy`). STOP writes the save. A locked (major 2) slot is never loaded or overwritten. |
| AC-5: Undo is one step | Pass | Undo and redo work. Edits under 1 s apart are one gesture. An undo of a load restores the previous slot. Undo never writes the flash. |
| AC-6: Cut mid-save in the app | Pass | `save_cut.txt`: cuts at N = 0, 16, 1 000, 2 900 and 2 935 bytes, then power, give P1 whole each time. A save with no cut then works. |
| AC-7: TUNINGs kept | Pass | MTS tables come back after power. An `OBJ_TUNING` of another version gives 12-TET. |
| AC-8: Nothing else moves | Pass | gcc, clang, sanitize, target, cost, ui-rules, app-test, app-device and `check_store_map` all pass. Every audio golden is byte-identical and the UI goldens are unchanged. Engine RAM and `.app_ram` are unchanged. SRAM free is 9 520 B (was 9 824). `mutate_project.py` killed 76 of 76; the other scripts build. |

## Accomplishments

- **A versioned, self-checking project format.** A file is checked whole before anything is written. Every index
  and count is then sanitized, so even a CRC-valid file of random bytes cannot take the render out of bounds.
- **A power-cut test on the platform's own file code.** It covers both flash parts and every micro-operation of
  a save, with no copy of fm1-base's code.
- **SAVE, the SAVE LAYER and undo on the panel, with no budget line moved.** The undo shares the boot buffer.

## Files Created/Modified

| File | Change | Purpose |
|------|--------|---------|
| `core/seq/sanitize.[ch]` | Created | Every field of a loaded pattern or SCENE into its setter's range |
| `core/voice/kit.[ch]` | Modified | `npiq_kit_set_clamp` |
| `core/seq/seq.c` | Modified | `npiq_pattern_lock_clear` zeroes the freed slot (equal bytes) |
| `app/npiq/project.[ch]`, `project_layout.h` | Created | Format v1: encode (streamed), check, decode; the pinned layout |
| `app/npiq/app.c`, `app.h` | Modified | Slots, SAVE LAYER, undo, boot load, `OBJ_TUNING`, the APP_FILES contract, host probes and commands, `APP_HOST_REBOOT` |
| `app/npiq/units/*.c` | Modified | `sanitize.c` in core_unit, `project.c` in ui_unit |
| `ui/strings.h` | Modified | slot, saved, fail, wait, busy, locked, undo |
| `tests/test_sanitize.c`, `test_project.c`, `test_project_flash.c`, `flash_nor.[ch]` | Created | AC-1, AC-2, AC-2b, AC-3 |
| `tests/mutate_project.py`; `tests/mutate_*.py` | Created; Modified | Mutants of the format and sanitize; `sanitize.c` added to the core lists |
| `tests/golden/project_v1.{bin,sha256}` | Created | The frozen v1 file |
| `tests/sizeof_engine.c` | Modified | The layout checked by the target compiler |
| `app/npiq/tests/save.txt`, `save_cut.txt` | Created | AC-4 to AC-7 on the simulator |
| `docs/PROJECT-FORMAT.md` | Created | Format, trust, bump rule, index list |
| `docs/APP.md`, `CONTROLS.md`, `FLASH-MAP.md`, `CHANGELOG.md` | Modified | Projects, SAVE, what is written and when |

## Deviations from Plan

### Summary

| Type | Count | Impact |
|------|-------|--------|
| Auto-fixed | 5 | Essential (RAM spare, RT-01/RT-02, clang memset, volatile cast) |
| Scope additions | 3 | Small (`npiq_project_check`, host commands `save_fail` / `bpm` / `tun_bad`, quiet and slot-hold rules) |
| Deferred | 2 | RT-03, and the erase stall on tails at M0 |

**Total impact:** essential fixes. No budget line moved. The format and the behaviour are as approved.

### Auto-fixed Issues

**1. SRAM: the plan missed fm1-base's 8 KiB spare**
- **Found during:** Task 2 (`make app-device`).
- **Issue:** free 6 752 B, under the 8 192 B kept spare. The undo's 2 888 B had been counted against 9 824 B free.
- **Fix:** the undo's pattern reuses `boot_pat`, which is dead after `npiq_init_instrument` copies it
  (core/engine.c:179–180).
- **Verification:** app-device passes with 9 520 B free. The RT review confirmed the reuse is safe.

**2. RT-01 [S2]: an erase while stopped could cut tails or KEYS notes**
- **Fix:**
  - the app writes only after 500 ms stopped with no KEYS note sounding;
  - one erase a frame;
  - the slot is written to the settings 2 s after its last change.
- **Bug found while fixing:** `quiet_at = now | 1` underflowed when `now` was even. It is replaced by a flag.
- **Verification:** the `save.txt` timings were adjusted and the `quiet_ms` probe added.

**3. RT-02 [S3]: tempo and factory patches requested before the load's publish**
- **Fix:** they are now requested after the publish (`sv.after_load`).

**4. clang turned the unused-lock zeroing in `sanitize.c` into `memset`**
- **Fix:** a volatile element pointer with no cast, as in seq.c.
- **Verification:** the forbidden-reference check passes on clang and on the target.

**5. A volatile pointer cast in `project.c`, which the fm1-base build forbids**
- **Fix:** the copy takes a `volatile void *` parameter instead.

Mutation testing also found 8 survivors in the first run (69 of 77). Seven were test gaps, now covered. One was
equivalent and its redundant code was removed. The final run killed 76 of 76.

### Deferred Items

- **RT-03 [S3]**: KEYS key-ups are dropped when the live note queue is full. This predates 07-02, but a load or
  an undo now reaches it too. To 07-05.
- **[M0]**: the real erase stall on a long reverb tail after STOP (8–17 ms), and the first real write on both
  flash parts.

### Other notes

- The new UI is shown in simulator PNGs (`build/app/save-*.png`), not as new `ui_render` golden scenes.
- `flash_fail` fails only the store objects, so the app adds `save_fail` for the project file.
- There is no tempo control before 07-05; the host command `bpm N` sets the tempo.

## Skill Audit

| Expected | Invoked | Notes |
|----------|---------|-------|
| /dsp-implementer | ✓ | Before `sanitize.c` (no DSP; the core rules applied) |
| /rt-safety-reviewer | ✓ | By an agent after Tasks 1–2. Verdict: rejected until RT-01 was fixed, then approved with S3 (RT-03 kept) |

All required skills were invoked ✓

## Next Phase Readiness

**Ready:**
- 07-03 (MIDI USB) can map program change to the slots (`load_ask`) and save through the same state machine.
- 07-05 can add a tempo control. It becomes part of the project, which already carries the tempo.

**Concerns:**
- The project format v1 is frozen at the first public release. Any change to `pattern.h` or `scene.h` after that
  is a major-version bump with a decoder (docs/PROJECT-FORMAT.md).
- SRAM free is 9 520 B, so 1 328 B above the 8 KiB spare.

**Blockers:** None

---
*Phase: 07-persistencia-midi-e-acabamento, Plan: 02*
*Completed: 2026-12-26*
