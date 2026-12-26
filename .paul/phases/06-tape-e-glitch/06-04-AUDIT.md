# Enterprise Plan Audit Report

**Plan:** .paul/phases/06-tape-e-glitch/06-04-PLAN.md
**Audited:** 2026-12-25T14:45:00-03:00
**Verdict:** conditionally acceptable → ready after the upgrades below

---

## 1. Executive Verdict

Conditionally acceptable. The plan keeps the risk low: core/ is untouched, so every audio golden stays bit for bit.
It also states a prediction that a byte diff can check.

As written, it would have failed its own goldens and its own AC-24 check:
- The `rec` fixture sets `tape_rec = 1`, and the plan re-defined 1 as "armed, white", so rec.png would change.
- The sweep demanded identical pixel sets for every pictogram. That is false for the mutes, the SCENE letter, the
  clock name and the battery, which change pixels inside their places by design.

The spinning reels would also have read backwards at high speed (wagon-wheel). The line was read from the UI with
plain loads while the render writes it, and the AC-1 reference test had no home.

With the five must-haves applied, I would approve it.

## 2. What Is Solid

- **Read-only UI over the render's state, with no new core/ field.** The engine has 44 B left. The 06-02 and 06-03
  pattern (the UI writes words, the render writes counters) is kept, with no new shared word.
- **A zeroed `ui_tape` draws nothing.** Together with "len = 0 skips the path", this makes the prediction for the 30
  old scenes and the boot screen credible. Any byte change is caught by `ui.sha256`.
- **A bounded scan:** 32 buckets a frame, 16 384 reads at most, and restarts tied to render counters (firsts,
  erase_ack) instead of guesses.
- **Integer-only drawing** in ui/, with the 32-bit range stated (no `__udivdi3`, learned in 06-03).
- **AC-22 made mechanical** (`--knob-step`), not by eye.

## 3. Enterprise Gaps Identified

1. **`tape_rec` re-encoding breaks rec.png.** `host/ui_fixtures.c` case 4 sets `tape_rec = 1`, meaning red. The plan
   made 1 mean white.
2. **The AC-24 sweep is ill-defined.** "Same pixel set" fails for the mutes (filled vs outlined), the SCENE (a/b), the
   clock (int/usb/trs) and the battery fill. The real requirement is fixed boxes, not fixed pixels.
3. **Temporal aliasing of the reels.** Three identical spokes have a 120° symmetry. At 1 turn/s at 100 % and a 100 ms
   redraw, 200 % gives 72° a redraw: past 60°, so the spin reads backwards. That violates "spin = varispeed" (HANDOFF
   §5.5.7).
4. **Plain loads of memory the render writes.** The compiler may cache or merge them, or hoist them out of the
   scan loop. On host with -O2 this is undefined behaviour in C terms.
5. **AC-1's "reference scan in the test" had no test file.** Bucket boundary math (len not a multiple of 256,
   MIN_LEN) was untested.
6. **`static const ui_stage zero` in `live_stage_init` grows with the model.** If the toolchain puts a zero-initialized
   const in .bss, the RAM cost of `peak[256]` doubles.
7. **Unspecified first-pass state.** len = 0 while FIRST. The screens' behaviour there was implicit.
8. **Which head the LANE shows during a gesture** was unspecified (rd is the glitch head then).
9. **`check_app_sim.py`'s AC-23 rule.** A simulator shot taken while the TAPE writes would show the red write head and
   fail if added to the `clear` list.
10. **Scan work at boot.** The scan would run over an empty TAPE every frame for nothing.
11. **Wear sweeps were limited to 2 of the 4 new scenes.**

## 4. Upgrades Applied to Plan

### Must-Have (Release-Blocking)

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| M1 | tape_rec re-encoding changes rec.png | Objective D, Task 1, AC-5, verification | 0 idle / 1 writing (red, unchanged) / 2 armed (white); tape.txt sequence 0 → 2 → 1 → 0 |
| M2 | AC-24 sweep ill-defined | AC-5, Task 2 | Fixed non-overlapping box table in ui/stage.h; every non-black pixel inside its box in every state; the reel's pixel set identical |
| M3 | Reel spin aliasing | Objective B, AC-2, Task 2 | One marked spoke (360° symmetry), ½ turn/s at 100 %; step < 180° at 200 % and 100 ms; 32-bit index formula |
| M4 | Non-volatile reads of render-written memory | Objective item 1 | `const volatile int16_t *` for the line, `const volatile uint32_t *` for state words |
| M5 | AC-1 reference test missing | Task 1 files, action, verify; verification | `test_tape_scan` and `test_tape_fill` in tests/test_live.c (MIN_LEN, odd len, full len, restart rules, 32 a call, clamps, page map) |

### Strongly Recommended

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| S1 | Zero model copy may double the RAM growth | AC-6, verification | .bss read per symbol from the map; replace the zero copy if it is in RAM |
| S2 | Scan work while empty | Task 1 | No scan while len = 0; state reset |
| S3 | LANE head during a gesture | Objective item 3 | The LANE marks the sounding head; flow head and window on SOUND only; no marker off-page |
| S4 | First-pass screens | Task 1 | len = 0 draws the empty state; the red reel carries the first pass; tape.txt checks it |
| S5 | App-sim red rule | Task 2, files | Shots while writing go in a list allowing red only on the reel and the write head |
| S6 | Wear sweeps on 2 of 4 scenes | Task 2 | Sweeps on all four; red unchanged by the wear pass |

### Deferred (Can Safely Defer)

| # | Finding | Rationale for Deferral |
|---|---------|----------------------|
| 1 | Show the wave of the first pass while it records | len is unknown until the loop closes; the red reel shows the state; revisit after listening on the device |
| 2 | Mutation script for the scan and the page map | test_live's reference checks cover the boundaries; mutants are run in 06-05's closing audit if wanted |
| 3 | UI cost and the scan's reads on the device | [M0]: host `--bench` is stated now; device timing needs the M0 |

## 5. Audit & Compliance Readiness

- **Evidence is reproducible:**
  - byte-level prediction for 30 PNGs and every audio golden;
  - mechanical checks for AC-22 and AC-24;
  - a reference test for the scan;
  - per-symbol RAM from the map.
- **Silent failures are prevented:** red is checked by three tools (check_stage_png, check_app_sim, the wear sweep's
  red count). The box table fails loudly when a pictogram drifts.
- **Reconstruction:** EVIDENCE holds the runs, the ui.sha256 diff (4 added lines only) and the bench numbers.
- **Ownership:** Carlos approves the look at the checkpoint. Budget lines are unchanged.

## 6. Final Release Bar

What must be true before this plan ships:
- rec.png and the other 29 old scenes are bit for bit;
- the box-table sweep passes;
- spokes read the true direction at 200 %;
- test_live's scan and fill tests pass;
- .app_ram is unchanged and the .bss growth is stated per symbol.

Remaining risks: the UI's frame time on the device (M0), and visual clutter of the dithered wave behind the dots, which
the checkpoint judges. I would sign it with the upgrades applied.

---

**Summary:** Applied 5 must-have + 6 strongly-recommended upgrades. Deferred 3 items.
**Plan status:** Updated and ready for APPLY

---
*Audit performed by PAUL Enterprise Audit Workflow*
*Audit template version: 1.0*
