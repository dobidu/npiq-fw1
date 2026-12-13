# 03-06 Evidence — TIME screen page 1, per-instrument JITTER and chance

## Task 1 — core/ (AC-1)

Skills loaded before the task: /dsp-implementer (adapted to C99), /rt-safety-reviewer (report below).

### What changed

| Where | Change |
|---|---|
| `core/seq/pattern.h` | `npiq_track_cfg.drop` (the TRACK's chance, stored as 100 − chance) in the former padding byte: the struct stays 596 B (static assert). `npiq_pattern.kit_jitter[8]`, `kit_drop[8]`: pattern 2 528 → 2 544 B |
| `core/seq/seq.c` | `jitter_samples` takes the percentage: TRACK + instrument, held at 100. `inst_plays`: own salt `SALT_DROP`, hash of (seed, TRACK + instrument, step, loop), roll `((h >> 8) × 100) >> 24 >= drop`, no hash at drop 0, never at ≥ 100. Called in `schedule_track` after the step's probability and condition and before the offset, so a skipped hit makes no event: no ball thrown, none cut |
| `core/engine.{h,c}` | `inst_hits[8]` beside `kit_hits` (sequencer events, bounces included; live notes are in `live_hits`) |
| `core/budget.h`, `tests/test_core.c`, `docs/BUDGETS.md` | SEQ 220 → 240, reserve 427 → 407 (floor 8.5 → 8.3 %), Carlos's decision (below) |
| `Makefile` | `SEQ_LOOP_TRIPS` for the merge's new layout (12 loops) |
| `docs/SEQ.md`, `docs/CORE.md` | data, scheduling step 2, randomness table, chance rule, counters |

### Deviation D1 — `drop`, not `chance`

The plan names the fields `kit_chance[8]` and `chance`, default 100. `npiq_pattern_init` and every test fixture
zero the pattern first, so a stored chance would default to 0 (silence) anywhere a pattern is built without the
init. Stored inverted (`drop` = 100 − chance), zero means "always plays". The UI and the app show chance (Task 3).

### Tests (gcc and clang, `make test` rc 0, `make sanitize` rc 0)

| Test | Checks |
|---|---|
| `test_inst_jitter` | reach = min(100, TRACK + instrument) % of ½ step for (0, 40), (30, 50), (80, 70); max within 5 % of the reach; under 2 % on the ½-step clamp (the sum held at 100, not piled on the edge); other instruments' offsets identical when one instrument's JITTER changes; `npiq_seq_planned_dev` unchanged |
| `test_inst_chance` | chance 0: 0 of 10 000; chance 70: within 68–72 %; the others at 100 % miss none; same events across block sizes (256 and random); step 50 % × kick 60 % and × clap 60 %: 56–64 % of the step's loops and 28–32 % in all; kick and clap together 32–40 % of the step's loops (independent rolls); TRACK chance 25 %: 22–28 % of 2 000; TRACK chance 0: none |
| `test_inst_chance_rico` | a RICOCHET step at chance 0: no events at all; a thrown ball and a plain hit 2 steps later at chance 50 %, 200 loops: where the later hit plays the ball is cut, where it is skipped the ball keeps bouncing past it (0 wrong; > 20 of each) |
| `test_inst_hits_chance` (engine) | `inst_hits` sum = `kit_hits` over the demo; snare chance 0 → snare 0 hits, kick and hat as before; a live snare at chance 0 still sounds |
| goldens | d065e8d6 (core), 8f882216 (KIT, every block size), UI 5 scenes: unchanged |

### Cost (worst case, `make cost`)

The new code moved the optimiser's layout of the merge: 12 loops instead of 11. Its three merge loops were bounded
from the disassembly (docs/BUDGETS.md, "Per-instrument chance and JITTER"). The old layout had the bounce's write
to `out[]` (about 25 instructions, run once a bounce, up to 33 a block) inside the loop bounded @12: an undercount
of about 2.6 a frame at × 2. Corrected, the old code would have been ~224 of 220.

| | Before | After |
|---|---|---|
| `npiq_seq_block`, per block | 28 012 (model, @12 undercount) | 29 476 |
| sequencer, × 2 | 218.8 of 220 | **230.3 of 240** (96 %) |
| render (SEQ + KIT + MIX + LIMITER), × 2 | 3 042.6 of 3 043 | **3 058.9 of 3 063** |
| `sizeof(npiq_engine)`, target | 13 000 B | 13 064 B |

The `% 100` of the first version was replaced by a multiply-shift (−187 cycles a block). Over the 220 line, the
plan's STOP was taken: Carlos chose SEQ + 20 from the reserve (427 → 407, 8.3 %), 2026-12-13. The merge's
`best == TRACKS` exit test (2 instructions) sits in the @12 loop but runs every round: + 0.8 a frame at × 2, inside
the 4.1 margin.

### Mutations (core)

| # | Mutation | Caught by |
|---|---|---|
| M1 | chance salt = the step's (`SALT_PROB`) | survived: equivalent in effect. The step's roll reads `(h >> 8) % 100` (low digits), the chance `((h >> 8) × 100) >> 24` (high fraction): uncorrelated even on the same hash. Replaced by M1b |
| M1b | chance hash without the instrument (one roll for the whole step) | `test_inst_chance` (kick and clap together 2 977 of 4 993, want ~36 %) |
| M2 | instrument JITTER not added | `test_inst_jitter` |
| M3 | JITTER sum not held at 100 | `test_inst_jitter` (285 of 801 on the clamp); survived first, caught after the edge check was added |
| M4 | KIT reads the TRACK's drop | `test_inst_chance`, `test_inst_chance_rico` |
| M5 | `inst_hits` always index 0 | `test_engine` `test_inst_hits_chance` |
| M6 | chance hash without the loop | `test_inst_chance`, `test_inst_chance_rico` |
| M7 | skipped hit still sounds | `test_inst_chance`, `test_inst_chance_rico` |
| M8 | roll inverted (`<` for `>=`) | `test_inst_chance` |

A first run of the mutations passed every mutant: the script built without `HCC=gcc`, so `build/gcc/` was never
rebuilt. Found by hand (M2), the script fixed and the whole set rerun.

### RT review (/rt-safety-reviewer) — Task 1's diff

Entry: `npiq_render` (audio interrupt) → `npiq_seq_block` → `schedule_track` → `inst_plays`, `jitter_samples`
(both `NPIQ_INLINE`, in RAM code with their caller); `instrument_chunk` (the `inst_hits` store). No function
without source.

- **A (forbidden).** No allocation, lock, I/O, printf, flash or call added: `inst_plays` is integer ALU + the
  inline hash; the divide of the first version was removed. `nm build/target/core/seq/seq.o`: no new undefined
  symbols; `check_core_symbols.sh` passes (no memcpy/memset/libc).
- **B (contracts).** n = 0, block-size independence: `test_inst_chance` compares block 256 with random blocks; the
  KIT golden holds for 1/7/64/256/1000/4096/random. Bounded work: one hash per instrument per step at most
  (`@11`), counted in `make cost`.
- **C (communication).** `kit_jitter`, `kit_drop`, `drop` are pattern fields: read only from the pattern the render
  owns (the 03-03 handover at a block start), never from the UI's copy. `inst_hits[8]`: `volatile uint32_t`,
  aligned, one writer (render), the UI only reads: no tearing on a 32-bit core; wraps at 2^32 like `kit_hits`.
  Index masked with `& 7`.
- **D (numeric).** Integer only. `amp` ≤ 100 × half (< 2^17) × … as before; `(h >> 8) × 100` < 2^31.

Findings: none. S1 0, S2 0, S3 0. Black boxes: none. **Verdict: approved.**

## Task 2 — the TIME view in ui/ and live.c (AC-2, AC-3, AC-3b)

### What changed

| Where | Change |
|---|---|
| `ui/stage.h` | `enum ui_screen`; `ui_stage` gains `screen`, `band_focus`, `band_track[4]`, `band_label[4]`, `band_num[4]`, `band_steps[4]` (all zero on the STAGE: a zeroed model draws the STAGE as before) |
| `ui/stage.c` | `lane_band` reads the band fields on TIME (label string or step number, colour source, focus band, ruler up to `band_steps`); knob band: `edit_unit = UI_KNOB_BLANK` draws no unit; `format_count` for the page numbers (no string literal: ui-rules) |
| `ui/strings.h` | `hats`, `rest`, `rico` appended (ids of earlier strings unchanged) |
| `app/npiq/live.{h,c}` | `fill_page` shared by the STAGE (`live_lane_page`) and TIME: halo per instrument from min(100, TRACK + instrument JITTER), state from step probability × instrument (TRACK) chance; `live_time`, `live_kit_group`, `LIVE_NO_PAGE` |
| `host/ui_render.c` | scenes `time-kit`, `time-fm` from the demo pattern through `live_time` |
| `tests/check_stage_png.py` | TIME scenes: no red, contrast ≥ 7:1, a label per band, the LENS text in the focus band only, pages past the length = ZERO-LINE only |
| `tests/test_live.c` | `test_time_kit`, `test_time_pages`, `test_stage_truthful` |
| `tests/test_ui.c` | `test_blank_unit` |
| `docs/UI.md` | "TIME, page 1 (03-06)"; the two new scenes |

### Deviation D2 — no dimmed label

AC-3 asks for the label of a page wholly past the length to be dimmed. HANDOFF 5.5.2 says text is white `#FFFFFF`
and never wears, `ui/palette.h` says text is never dimmed, and AC-14 (`check_stage_png.py`, `test_ui`) requires
every text at ≥ 7:1 in the text colour. The label stays white; the cue is the band itself: the ruler stops at the
TRACK's last step and a page past the length shows the ZERO-LINE only (checked from the pixels). `band_dimN` in
app_expect (Task 3) still reports it. To confirm at the checkpoint.

### References (AC-6)

Per-file sha256 before and after `make golden-ui GOLDEN_UPDATE=1 REASON="03-06 TIME references (time-kit, time-fm
added; STAGE scenes unchanged)"` (ui.sha256 31a57db91b9cfdcf → 8201b1f6d0e709f4, logged in tests/golden/README.md):

| File | Before | After |
|---|---|---|
| basic.png | b22d14fde92b06db… | b22d14fde92b06db… (identical) |
| drag20.png | 43d4e7da7c27cf65… | 43d4e7da7c27cf65… (identical) |
| states.png | 098508dca0ef0807… | 098508dca0ef0807… (identical) |
| editing.png | 7cfb6a03b9aaaaca… | 7cfb6a03b9aaaaca… (identical) |
| rec.png | 32d9ca4c71d7740e… | 32d9ca4c71d7740e… (identical) |
| time-kit.png | — | f26316257f6ea8b3… (new) |
| time-fm.png | — | fc4a31083e62d4ba… (new) |

`ref_demo.png` (the simulator's boot STAGE) and every 03-03..03-05 simulator script pass unchanged (`make test`).
`git diff --stat tests/golden/`: ui.sha256 + 2 lines, README.md + 1 line, 2 new PNGs.

### Checks

`make test` rc 0 (gcc and clang: "ui golden ok: 7 scenes", "TIME: bands labelled, LENS in the focus band only,
pages past the length show the ZERO-LINE only"), `make sanitize` rc 0, `make target`: `ui/stage.o` 2 219 → 2 379 B;
`sizeof(npiq_engine)` 13 064 (unchanged by this task).

### Mutations (ui/, live.c)

| # | Mutation | Caught by |
|---|---|---|
| U1 | open hat mapped to "rest" (KIT group mapping) | `test_live` `test_time_kit` |
| U2 | KIT focus band = the page, not the focus instrument's group | `test_time_kit`; ui golden (time-kit); `check_stage_png` (LENS in band 1, expected 2) |
| U3 | ruler drawn past the length | ui golden (time-fm); `check_stage_png` (24 px off the ZERO-LINE in bands 3 and 4) |
| U4 | dot state ignores the instrument / TRACK chance | `test_time_kit`, `test_time_pages`, `test_stage_truthful`; ui golden (2 scenes) |
| U5 | halo ignores the instrument's JITTER | `test_time_kit`, `test_stage_truthful` |
| U6 | STEPS' page ignored on TIME | `test_time_kit`, `test_time_pages` |
| U7 | unit drawn for `UI_KNOB_BLANK` | `test_ui` `test_blank_unit` |

U2 and U3 first failed to build (`-Werror` on the unused parameter / variable) and were rewritten to compile.

## Task 3 — ENV / HOME and the TIME knobs in the app (AC-4, AC-5, AC-6)

### What changed

| Where | Change |
|---|---|
| `app/npiq/app.c` | ENV → TIME, HOME → STAGE (`set_screen`: every band dirty, two a frame; ENV again nothing); ENV lit in TIME; `lane_build` uses `live_time` on TIME; the focus TRACK's playhead redraws all four bands on TIME; `time_knob` (KIT: the focus instrument's DRAG, JITTER, chance, RICOCHET count; others: TRACK DRAG / JITTER as the STAGE's `knob`, chance, count); `want` keyed by instrument (`idrag10`, `ijitter`, `ichance`, `irico` [8]) and TRACK (`tchance`, `trico` [4]), applied at the handover after the TRACK settings, before STEPS' queue; knob labels drag / jitter / chance / rico on TIME (KNOB 3-4 blank while a step that is on is held); new app_expect keys; host-only snapshots (`hitsnap` / `hitsinceN`, `devsnap` / `devmaxN`) and `want_waits` |
| `app/npiq/tests/time.txt` | the 03-06 simulator script (below) |
| `app/npiq/tests/time_demo.txt`, `Makefile` `demo-time` | the checkpoint's session; `app-test` runs `time.txt` and `check_app_sim.py time` |
| `tests/check_app_sim.py` | `time`: no red in any shot; the STAGE after ENV / HOME equal to before, pixel for pixel; a label in every TIME band and the LENS text in the focus band only (from white pixels); FM's pages past the length = ZERO-LINE only; the STAGE's KIT LANE changes after the instrument edits; ENV lit in TIME, not after HOME |
| docs | CONTROLS.md (ENV, HOME, TIME knob rows, SEL + ALGORITHM on TIME, checked by), APP.md (TIME section, RAM, build, app_expect), CHANGELOG 03-06 |

### time.txt (simulator, 12.1 s, every expectation ok)

| Step | Expected and seen |
|---|---|
| boot, ENV | `screen` 1, `band_focus` 0 (kick), `band_dim0` 0, `bands_max` 2, `dirty` 0 after 100 ms; leds `buttons ENV SEQ` |
| ENV again, HOME | `screen` stays 1; HOME: `screen` 0, `band_focus` −1; `t_stage1.png` = `t_stage0.png` (checker) |
| SEL + ALGORITHM | `inst` 1, `band_focus` 1 |
| KNOB 1 +10 | `idrag` 25, `edit` 0; a loop later `kit_dev1` **1103** samples (25 ms, the KIT TRACK's JITTER at 0) |
| KNOB 3 −30, −70 | `ichance` 70 then 0 (`edit` 2); over the next loop `hitsince1` **0**, `hitsince0` 9 (> 4) |
| KNOB 4 +2 | `irico` 10, `edit` 3 (no unit: `test_blank_unit`) |
| closed hat, KNOB 2 +100 | `ijitter` 100; over a loop `devmax2` > 1 334 (half its 2 668-sample reach) |
| burst + focus change | `want_waits` > 0 (a PENDING publish met); snare `idrag` 26, closed hat `idrag` −6: each delta on its own instrument |
| HOME | the STAGE's KIT LANE changed (muted snare, hat halos; checker) |
| FM, length 20, ENV | `band_dim0..3` = 0 0 1 1, `band_focus` 0; OCT+ → `page` 1, `band_focus` 1; KNOB 3 −50 → `tchance` 50; KNOB 4 +1 → `trico` 9 |
| KIT, snare, hold w4 + KNOB 1 +5 | `heldon` 1, `edit` 0, `idrag` stays 26 (the knob went to the lock), `lock4` 50, `step_on4` 1 after release |
| HOME | `screen` 0; leds without ENV |

One bound changed while writing the script: `hitsince0 >10` → `>4`. The kick's 4 steps plus whatever bounces of its
RICOCHET survive the next kick's cut made 9 over 2.1 s.

### Earlier scripts (AC-6)

stage, audio, controls, steps and keys pass unchanged (no expectation edited); `ref_demo.png` = the boot shot.

### Checks

| Check | Result |
|---|---|
| `make test` | rc 0: goldens d065e8d6, 8f882216 (gcc, clang, every block size); ui golden 7 scenes; simulator scripts stage audio controls steps keys time; `time ok` |
| `make sanitize` | rc 0 |
| `make target` | `sizeof(npiq_engine)` 13 064 B |
| `make cost` | sequencer 230.3 of 240; render 3 058.9 of 3 063 (Task 1) |
| `make app-device` | built, **not installed**: app RAM code 18 172 → 18 420 B, 30 functions, all with their RAM callees; image 109 372 → 111 792 B; SRAM free 376 504 B. Warnings: fm1-base's own `supply_t` (pre-existing), and the existing note that `fm1.toml` has no install/screenshot fields |
| `make demo-time` | build/app/time/: play.wav, 01..09 shots, leds.txt (`buttons ENV SEQ PLAY …`, then `buttons PLAY …`) |

The demo's first draft dragged the snare to 30 ms: past the ±25 ms LENS, its dots sat on the band's bottom edge,
correct but hard to read. The demo now uses 22 ms.

### Mutations (app)

| # | Mutation | Caught by |
|---|---|---|
| A1 | the handover applies an instrument's DRAG delta to the focus instrument | time.txt (`idrag` 27 for 26, −7 for −6) |
| A2 | HOME / ENV does not mark the bands dirty | time.txt (`band_dim0` 1: the bands never rebuilt) |
| A3 | a delta dropped while the publish is PENDING | time.txt (`idrag` 25 for 26) |
| A4 | KNOB 3 on the KIT edits the TRACK's chance, not the instrument's | time.txt (`ichance`, `hitsince1` 3 for 0) |

Mutations in all: 19 caught (core M1b–M8, ui U1–U7, app A1–A4), one equivalent recorded (M1).

## Checkpoint (AC-7)

2026-12-13: Carlos approved (`make demo-time`): D-groups, D-pages, D-rico4, D-chance, D1 (drop) and D2 (no dimmed
label) confirmed.
