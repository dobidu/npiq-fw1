# Enterprise Plan Audit Report

**Plan:** .paul/phases/07-persistencia-midi-e-acabamento/07-02-PLAN.md
**Audited:** 2026-12-26
**Verdict:** conditionally acceptable → ready for APPLY after the upgrades below (applied)

---

## 1. Executive Verdict

Conditionally acceptable. The storage layer is borrowed from fm1-base (A/B files, CRC, read back before the head),
which is the right call, and the plan never writes outside plat.h. As drafted it had four ways to lose or corrupt a
user's work that the ACs did not catch:
- a raw-struct format with no rule for the next layout change;
- a CRC-valid but hostile file reaching the audio thread through an unchecked index;
- the flash written while playing through the settings object;
- a downgrade overwriting a newer project.

With the upgrades applied I would sign it for the host part. The device part stays [M0].

## 2. What Is Solid

- **The A/B file comes from the platform.** fm1-base's `plat_file_*` handles torn writes (the head is written last,
  after read-back), so the app does not reimplement them.
- **Decoding is all-or-nothing.** The whole file is checked before the edit copy is touched, and a refused file
  leaves the live state as it was.
- **The format is host-testable.** `project.c` has no plat.h, and the CRC and A/B logic run over a NOR model,
  not only through the simulator.
- **Scope is tight.** The flash map does not move, `platform/` is not touched, and core gains only a UI-side
  sanitizer.

## 3. Enterprise Gaps Identified

1. **No layout-change rule.** PATT is the raw `npiq_pattern`, so the next field added to the pattern (07-03 is
   likely to add MIDI fields) would refuse every saved project. Nothing would fail in CI until a user lost a save.
2. **Encoding is not shown to be deterministic.** Padding or stale bytes could vary between equal states, which
   breaks AC-1 and makes the frozen file meaningless.
3. **Bad indices can reach the audio thread.** A sanitizer described only as "every field into its range" leaves the
   index and count fields to whoever writes it. A missed one is an out-of-bounds read on the audio thread: a crash.
4. **Pending edits are not cleared on load.** App deltas (`want.*`, step holds, the live queue) would apply on top
   of the loaded project. The edit copy can also be busy (PENDING/STALE) when a load arrives.
5. **Tap and hold of SAVE are not separated.** The draft gave no threshold, so a slow tap could undo.
6. **The flash can be written while playing.**
   - Loading or copying changes the current slot, and the slot lives in `OBJ_SETTINGS`. A `plat_store_save` erases a
     sector and silences the sound, which breaks decision 4.
   - What happens to a pending save when a load or copy comes in was not defined.
7. **A downgrade can overwrite a newer project.** A file the decoder refuses (a newer major version) would be
   overwritten by the next SAVE. The A/B file keeps the old copy for only one more save.
8. **Undo of a load was ambiguous** about the slot number.
9. **The CRC must match.** `plat_file_commit` checks the caller's CRC against zlib's crc32 (`cp_crc`). A mismatched
   implementation fails every save, and only on the device path.
10. **The image size was not stated.** New XIP code goes into a 581 KB slot.

## 4. Upgrades Applied to Plan

### Must-Have (Release-Blocking)

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| M1 | Format frozen per version | AC-2b (new), Task 1 step 6, files | Layout fingerprint pinned with the version; frozen `project_v1.bin` must still decode; a bump rule in PROJECT-FORMAT |
| M2 | Deterministic bytes | AC-2b, Task 1 step 6 | Test that equal fields from different edit histories encode to the same bytes |
| M3 | Index and count fields safe for the render | AC-2, Task 1 step 7 | Index list taken from the code; 1 000 random sanitized patterns rendered under ASan + UBSan |
| M4 | Load clears pending edits and waits for the edit copy | AC-4, Task 2 step 8 | Added |
| M5 | Tap and hold at 300 ms; a key cancels both | AC-4, Task 2 step 8 | Added |
| M6 | No flash write while playing (settings and TUNINGs included); one pending save bound to its slot; load or copy refused while one is pending | AC-4b (new), Task 2 step 8, verification | Added, with expect counters |
| M7 | Locked slots: a refused file is never saved over | AC-4b, Task 2 step 8 | Added |

### Strongly Recommended

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| S1 | Undo of a load restores the slot; undo never writes | AC-5, Task 2 step 8 | Added |
| S2 | The app's CRC-32 equals fm1-base's `cp_crc` | Task 1 step 8 | Added |
| S3 | Image size and .app_ram stated; new code is XIP only | Task 2 step 9 | Added |

### Deferred (Can Safely Defer)

| # | Finding | Rationale for Deferral |
|---|---------|----------------------|
| D1 | Flash wear: about 100 k erase cycles a sector, and each save erases one sector of the other copy | At stage and studio rates that is decades of saves per slot. It is measured and stated at M0 with the real part |
| D2 | A computer reading a project while a save is writing (companion) | fm1-base serialises `plat_file` (one write at a time; `app_file_busy`). Reads are of the current copy, and the head is written last |
| D3 | Migration code for v1 → v2 | No v2 exists. The rule and the test that forces it are in place (M1) |
| D4 | A pending save lost if the power is cut before STOP | Carlos accepted this with decision 4(a). It is shown by the blinking LED and documented |

## 5. Audit & Compliance Readiness

- **Evidence.** Fixed-seed tests, a frozen v1 file with its hash, NOR cuts at every point on both variants, and
  app-test logs. The numbers go into EVIDENCE.
- **Silent failures.**
  - A failed save is shown, and its rc is exposed as `save_rc`.
  - A refused load is shown and leaves the state as it was.
  - A slot that cannot be read is locked, never overwritten.
  - A pending save is visible on the SAVE LED.
- **Reconstruction.** `PF_MAGIC` heads carry a sequence number and a CRC, and the project carries its version. A
  dump of the data area (`flash_dump`) is enough to see what was saved.
- **Ownership.** The format is the app's. The A/B layer is fm1-base's, used unchanged. The flash map is frozen at the
  first public release (FLASH-MAP.md).

## 6. Final Release Bar

- **Must be true before this ships:** every AC including 2b and 4b passes; the fingerprint and `project_v1.bin` are
  pinned; the ASan render is clean; no flash write happens while playing in any script.
- **Remaining risk:** the real write and erase behaviour of both parts is unproven until M0. The model only follows
  plat.h's description of them.
- **Sign-off:** I would sign the host part with these upgrades. The device part is not signed until the [M0] run.

---

**Summary:** Applied 7 must-have + 3 strongly-recommended upgrades. Deferred 4 items.
**Plan status:** Updated and ready for APPLY

---
*Audit performed by PAUL Enterprise Audit Workflow*
*Audit template version: 1.0*
