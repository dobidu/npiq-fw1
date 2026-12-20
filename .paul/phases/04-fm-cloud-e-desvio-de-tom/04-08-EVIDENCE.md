# 04-08 EVIDENCE

## Task 1: sound blocks in the pattern, compare and apply in the engine

Skills: /dsp-implementer loaded before the task; /rt-safety-reviewer before it closed (report below).

### What was built

- **Patch headers.**
  - `core/voice/fm_patch.h` and `core/voice/cloud_patch.h` now hold the patch structs and their range constants. They
    were moved out of `fm.h` / `cloud.h`, which include them.
  - Why: `fm.h → vpitch.h → pattern.h` is an include cycle. With the patch structs in `fm.h`, the pattern could not
    hold a patch.
- **Pattern.**
  - `npiq_fm_sound` (76 B) and `npiq_cloud_sound` (52 B) are in `npiq_pattern`. Each holds own, factory and the whole
    patch.
  - `npiq_pattern_fm_sound_set` / `npiq_pattern_cloud_sound_set` copy the block, clamp own and factory, zero the
    pads, then clamp the patch with the existing patch clamps.
- **Engine.**
  - New fields: `fm_sound_in` / `cloud_sound_in` (the engine's copies), `fm_cur` / `cloud_cur` (the patch in force)
    and `sound_applies`.
  - `sound_take` compares every word of the block (no early exit) through a `may_alias` word type, then copies it
    with volatile stores and counts it.
  - `fm_begin` / `cloud_begin`:
    - own 1 wins over a factory request; the request is remembered for own 0;
    - a new patch in force, or an edit of the own patch, is one `set_patch`, which re-applies the PITCH block;
    - otherwise a PITCH change alone is one `set_pitch`;
    - an FM mode change forgets the routes.
- **Prepare guards** (audit must-have 3): every field the voices index, count or divide by was already bounded:
  - `npiq_fm_prepare`: alg, fb, level, coarse, fine, detune, vel, sustain, times;
  - `npiq_cloud_prepare`: osc 0..2, width, tune, fenv, cutoff, reso, key, level, vel, wave;
  - `npiq_tuning_get`: table;
  - `npiq_pitch_cents`: ref mod 12;
  - `npiq_pmod_set`: clamps its config.

  No DSP change was needed, and the random-block test proves it.
- **Demo and golden.**
  - `npiq_pattern_sound_demo` plays an edited KEYS (alg 1, fb 4, op 2 ×3, op 4 level 75, op 1 decay 250 / sustain 50)
    and an edited WARM (cutoff 64, reso 70, fenv +36, filter decay 600).
  - `npiq_pattern_sound_edit` is a second edit (FM alg 6 fb 6; CLOUD pulse 30 %, cutoff 80, one oscillator). It is
    handed over at frame 220 000 (`NPIQ_SOUND_DEMO_SWITCH`), between notes.
  - `npiq_render --sound-demo` renders it; `--own-copy` puts byte copies of the factory patches in own 1.

### Goldens and checks

- **Old goldens unchanged**, gcc and clang: core d065e8d6, kit 8f882216, fm_beat 0e87274d, cloud_beat 4ce52326,
  cloud_demo 03313963, pitch_beat 66e60cb9, fm aeb52a04, cloud 981c5389.
- **UI golden:** 13 scenes, all unchanged.
- **New golden** `sound_beat` f9cbb2086fe5ccea26d9ddaeac40f597bbfbe839524ea992dcfbf87a8e285923 (`make golden-sound-beat`;
  gcc = clang). It is equal at blocks 1, 7, 64, 128, 256, 1000 and random.
- **Factory copies:** own 1 with byte copies of the factory patches and no factory request gives fm_beat and
  cloud_beat bit for bit (Makefile check, gcc and clang).
- **`tests/test_sound_track.c`:** 46 checks, 0 failed.
  - own 0 with any bytes in the block is the factory sound bit for bit.
  - The own 1 copy equals the factory sound; the pools point at the engine's copies.
  - An edited patch gives a preparation equal to `npiq_fm_prepare(that patch)`. The CLOUD is untouched by an FM edit.
  - 10 000 unchanged calls take nothing.
  - A sound and a PITCH change land in one call, with the PITCH block over the new patch.
  - Precedence: own 1 plus a factory request in one call plays the pattern's patch; back at own 0 the requested
    factory patch plays.
  - An FM mode change from the pattern stops the voices and forgets a held key's owner.
  - Next-note rule: until the next note the edited engine sounds identical; from the next note it differs.
  - The pattern side clamps.
  - 10 000 seeded random blocks keep every prepared value and voice output finite (also under `make sanitize`).
- `make test`, `make sanitize`, `make target`: rc 0. Core symbols ok after the demo's struct copies became byte
  copies; the first target build found a memcpy in `demo.o`.
- **Sizes on target:**
  - `sizeof(npiq_pattern)` 2 608 → 2 736.
  - `sizeof(npiq_engine)` 20 196 → 20 592 (≤ 24 576): two patterns, the copies and the pointers.
  - `docs/FLASH-MAP.md` estimate 9 744 → 9 872 B against 12 256 B of room. `check_store_map` ok.

### Mutations

| Script | Caught |
|---|---|
| `tests/mutate_engine_sound.py` (new) | 18 of 18 |
| `tests/mutate_engine_pitch.py` | 20 of 20 |
| `tests/mutate_engine_fm.py` | 18 of 18 |
| `tests/mutate_engine_cloud.py` | 17 of 17 |

- The sound mutants: own ignored ×2, compare skipped, taken every call, wrong TRACK, pool pointed at the pattern,
  partial copy, partial compare, own edit not applied ×2, request wins, request forgotten, mode change keeps routes,
  current patch not remembered, three clamps, counter.
- On the first run, "mode change keeps the routes" was MISSED. A held-key owner check was added to
  `test_fm_mode_change`, and the mutant is now caught.
- Changed engine code meant three older mutant patterns no longer applied. They were re-pointed to the new code with
  the same meaning:
  - FM: "unknown patch taken", "mode change keeps owners";
  - CLOUD: "unknown CLOUD patch taken", "CLOUD patch never set";
  - PITCH: "own clamp missing", made unique.

### Cost (make cost, ×2, cycles a frame)

| Figure | Before | Now | Line |
|---|---|---|---|
| Engine FM code (CH + BEGIN + LIVE + WORDS) | 141.3 | 143.5 | FM_GLUE_MAX 142.3 → **over by 1.2** |
| Engine CLOUD code (CH + BEGIN + LIVE + POOLS + WORDS) | 87.9 | 89.5 | CLOUD_GLUE_MAX 87.9 → **over by 1.6** |
| FM pool | 848.6 | 848.6 | waiver 848.6 |
| CLOUD pool | 931.6 | 931.6 | waiver 948.0 |
| KIT + SEQ | 3 060.5 | 3 060.5 | 3 063 |
| Whole render | 5 069.9 | 5 073.6 | 4 496 (113 %, M0 decides) |

- The growth is `sound_take` on every call: compare of 19 / 13 words, plus the copy counted as taken.
- The worst call start counts a sound change, a PITCH change and a factory request on the same TRACK in one call:
  one `set_patch` with the PITCH re-apply, as before.
- `make cost` fails on the two glue lines. **For the checkpoint:** no line moves without Carlos.
- The model also changed:
  - `sound_take` gets its loop bounds from `FM_SOUND_WORDS` / `CLOUD_SOUND_WORDS` (19 / 13; the sizes are asserted
    in `pattern.h`);
  - `cloud_cost.py` reads `voice/cloud_patch.h` for the constants that moved there.

### RT review (/rt-safety-reviewer)

**Call graph from `npiq_render`:** `pools_begin → fm_begin / cloud_begin →`
- `pitch_take`, `sound_take`;
- `npiq_fm_set_patch` (`npiq_fm_prepare`, `band_table`, `pitch_apply`, `npiq_pmod_set`, `npiq_fm_all_off`);
- `npiq_cloud_set_patch` through `NPIQ_CLOUD_FAR` (`npiq_cloud_prepare`, `cl_pitch_apply`);
- `npiq_fm_set_pitch` / `npiq_cloud_set_pitch`, `route_forget`.

All sources are in core/; there are no black boxes.

**§A (forbidden):** no allocation, lock, I/O or libc. Struct copies are volatile word or byte loops; the symbol
check passes on host and target.

**§B (contracts):** n = 0 and any block size unchanged. The block is taken at a call's start, so the effect at each
voice's next note does not depend on how the render is split (`sound_beat` at 7 block patterns).

**§C (communication):** the UI writes only the non-live pattern. The render reads the live pattern, which is
read-only while live (the 03-03 handover), and copies the block into its own `fm_sound_in`. The pool points only at
that copy. The pool reads `fm->patch` / `cl->patch` only in `pitch_apply` / `cl_pitch_apply`
(`grep fm->patch core/voice/fm.c`: lines 726, 750, 773), inside the same call that re-prepares. No torn read is
possible.

**§D (numeric):** no new float state. The prepare functions bound every field; the random-block test proves no NaN
or Inf.

Findings:

```
RT-10 [S3] core/engine.c fm_begin / cloud_begin — a knob sweep on the SOUND screen hands a changed block over every
  call, so set_patch (npiq_fm_prepare with the band table: 9 002 cycles in BEGIN) can run every call for as long as
  the knob turns, not only on a rare factory change.
  Rule: 20 §B (bounded work per callback; Bencina 2011 "time-bounded"). Bounded at once a TRACK a call and counted in
  make cost's worst call start, so within the model; sustained cost during a sweep is the worst case, not a spike.
  Correction: none needed now. The app's handover cadence (one publish a frame, ~33 ms) keeps it to one call in
  about six at the 256 block; recorded for the M0 calibration.
RT-11 [S3] core/engine.c cloud_begin — npiq_cloud_set_patch runs from XIP (NPIQ_CLOUD_FAR) and now on every sound
  edit; its cache misses are outside the cost model (RT-03 class).
  Rule: 20 §A (no unbounded latency on the audio path); fm1-base PLAT_RAM_CODE note.
  Correction: decided at the M0 with the CLOUD-in-XIP decision (Deferred Issues).
```

Count: S1 0, S2 0, S3 2. Black boxes: none. **Verdict: approved with S3.**

## Task 2: the SOUND screen in ui/, FM and CLOUD, pages 1 and 2

### What was built

- **`ui/stage.{h,c}`:** `UI_SCREEN_SOUND` and the `ui_sound` view (118 B; `ui_stage` 3 266 → 3 384 B on the host).
  New knob formats SINT, FREQ and RATIO are shared by the knob columns and the value rows. Four figures:
  - **FM algorithm** (page 1): `ui_alg_op`, a const table of positions and wires per algorithm. The level fill is
    the 0–99 ruler, ratios sit under the boxes, the feedback loop is fb px tall, carriers drop to the output line,
    and the focus operator is in the TRACK colour.
  - **Envelope** (page 2, FM and CLOUD): the span rule is `ui_env_span` (100 ms / 1 s / 10 s / 40 s), with a 24 px
    hold.
  - **CLOUD filter** (page 1): log Hz ruler, dB ruler, the peak from reso (0 … +26 dB), −12 dB an octave, the
    fenv mark dashed, and the oscillators' small waves.
  - **Value rows** (bands 3–4): two columns of four.
- **`ui/strings.h`:** 36 new strings. `test_strings` passes (glyphs, ≤ 7 bytes).
- **`app/npiq/live.c`:** `live_sound` (it was planned in Task 3; written now so the scenes come from the app's own
  model), `live_note_hz` (integer, no libm) and `live_ratio100`.
- **Scenes appended:** sound-fm, sound2-fm, sound-cloud, sound2-cloud, sound-kit, from the sound demo's pattern.
  `golden-ui` was run with a REASON; ui.sha256 56c2e34d → d1e4b9c9.
  - The 13 earlier lines were compared before and after: identical.
  - `make test`: ui golden ok, 18 scenes, gcc and clang.
- **`test_ui`:** 542 checks, 0 failed.
  - Algorithms: each of the 8 checked against the table in docs/FM.md, retyped in the test. Every box is outlined in
    its colour and no two share a place. Carriers drop to the output line and the others do not. Every wire is
    there (a row's, or dropped along the bus) and the wire count per algorithm is right.
  - FM figure: the level fill to 1 px; the feedback loop exactly fb px.
  - Envelope: attack corner, sustain hold and release end to 1 px; the span rule.
  - Filter, at 3 cutoffs × 4 resonances: the peak column to 1 px of `ui_flt_x(cutoff)` and its row to 1 px of
    reso × 26 / 99; flat at 0 dB at reso 0; the cutoff marked on the ruler; −12 dB an octave.
  - CLOUD page 2: both envelopes drawn, in the TRACK colour and grey.
  - KIT: only band 2 inked.
- **Checks:** `make ui-rules` ok, `make target` ok.
  - `ui/stage.o` on the target: .text 7 318 → 12 306 B. It is UI code, not RAM code.
  - The new `.rodata.str1.1` (8 B) is `alg_nwires`, a byte table that ends in 0; it is not text.

### Deviation

The pixel test that every knob slot moves pixels in bands 1–4 (AC-5) moves to Task 3. A knob slot's effect is the
app's edit function, which does not exist before Task 3. That test will turn each of the 16 slots per engine through
the real edit path and `live_sound`, then draw. Done at view level in test_ui, it would only restate the view.

## Task 3: the app, cost, docs, emu-smoke

### What was built

- **`app/npiq/app.c`**
  - **Screen and lights.** EDIT opens SOUND, and EDIT again turns its page. The EDIT LED is lit on SOUND. HOME, ENV
    and LFO leave SOUND.
  - **Knobs.** `sound_knob` handles KNOB 1–4 and SEL + KNOB 1–4 on both pages and both engines:
    - the first edit copies the factory patch in force and sets own 1;
    - ms values use the glide's steps, the cutoff moves a note a detent, everything else one unit;
    - the FM's focus operator knob changes only the view.
  - **Back to factory.** SEL + EDIT sets own 0. SEL + ALGORITHM sets the request and the block (own 0, factory) in
    the same frame.
  - **SEL layer.** While SEL is held the knob row shows the LAYER's labels, and goes back on release.
  - **Handover.** The handover writes the whole blocks with `npiq_pattern_*_sound_set`.
  - **Pitch.** `cur_pitch` takes the patch in force: `live_pitch_patch` now takes patch pointers.
  - **Probes:** snd_*, sound_applies, lit_edit, band_snap / bands_moved (host only: a hash of each drawn band).
- **`app/npiq/tests/sound.txt`:** every expectation passes.
  - **All 31 knob slots move pixels in bands 1–4** (AC-5), checked through the real path: knob, then handover, then
    render, then `live_sound`, then the drawn bands:
    - FM: 8 on page 1 and 7 on page 2;
    - CLOUD: 8 on each page.
  - **Edits land as stated:** own 1 from the first turn, the block in the pattern one frame later, and the render
    playing the pattern's patch (`snd_playing 1`).
  - **SEL layer labels** appear and go back on release.
  - **SEL + EDIT** returns to keys: own 0, keys recorded, the render back on the factory patch.
  - **SEL + ALGORITHM with own 1, render held.** The request and the recorded factory agree at once (`snd_factory 2`
    = `snd_req 2`). The render keeps the pattern's patch (`snd_playing 1`, `cloud_patch 1`). Released, it takes
    both in one call: `cloud_patch 2`, `snd_playing 0`.
  - **Held note.** A held FM note (KEYS) keeps algorithm 5 across an edit to 4; the next note has 4.
  - **KIT:** knobs do nothing (`bands_moved 0`), one label.
  - **Navigation:** HOME, LFO, then EDIT works.
- **`check_app_sim.py sound`:** no red in any shot.
  - Bands 0–4 of `sound_patch.png` (FM page 1 on the KEYS factory patch, marked) are equal to
    `ui_render --scene sound-keys`, pixel for pixel. That scene is a reference only, not part of the golden.
  - The knob labels are there, each figure is in its TRACK colour, and the value rows are drawn.
  - The KIT shot is empty apart from one label.
- **`app/npiq/tests/sound_demo.txt`** is part of `make demo-app` and writes `sound_demo.wav`:
  - 51.5 s, peak 24 965, no clipping;
  - the FM's 8 algorithms, then feedback 0–7, then the CLOUD's cutoff sweep, resonance and oscillators;
  - shots `sound-demo-*.png`.
- **Docs:** CONTROLS (EDIT, the SOUND knob rows, SEL + ALGORITHM now drops own), APP ("SOUND", RAM added), BUDGETS
  (the 04-08 cost section), CHANGELOG. `check_budget_doc`: 35 rows ok.

### Checks

| Check | Result |
|---|---|
| `make test` | rc 0. Every golden unchanged; sound_beat ok; ui golden ok, 18 scenes, gcc and clang |
| simulator scripts | all 11 ok |
| `make sanitize` | rc 0 |
| `make target` | rc 0 |
| `make ui-rules` | ok |
| `make demo-app` | rc 0 |
| `make app-device` | rc 0 (build only, nothing installed) |
| `make cost` | rc 2: the two glue lines below |

`make app-device`:
- `.app_ram` 31 324 B in 104 functions, of 32 768: **1 444 B left** (was 1 716).
- Image 207 656 B; SRAM 120 088 of 475 136 B.

`make cost` (× 2, cycles a frame):

| Figure | Now | Line |
|---|---|---|
| Engine FM code | 143.5 | 142.3: **over by 1.2** |
| Engine CLOUD code | 89.5 | 87.9: **over by 1.6** |
| `sound_take` | 240 cycles a block | — |
| Whole render | 5 073.6 | 4 496 (113 %, reported, M0) |

`make emu-smoke` (run under `unshare -rn`, a hint only): pass.

```
boot: first non-blank frame at 160 ms
screen at 1900 ms vs ref_demo.png: identical (0 of 57600 pixels differ)
screen at 11500 ms (playing): 7 colours, 210 pixels changed since 1900 ms
audio vs host_instrument.wav: correlation 1.0000 at lag 1965 samples (44.5 ms)
emu-smoke: pass (a hint, not an acceptance criterion)
```

### For the checkpoint (AC-6: nothing hidden)

1. Engine FM code is 143.5 against `FM_GLUE_MAX` 142.3, and engine CLOUD code is 89.5 against `CLOUD_GLUE_MAX` 87.9.
   Both come from the per-call compare, `sound_take`. The decision is Carlos's; no line moved.
2. RAM code has 1 444 B free of 32 768.
3. **Next-note rule:** an edit is heard from each voice's next note, so a filter sweep on a held note is not heard.
   Live mid-note changes are deferred (audit).

## Checkpoint (human-verify): approved

Carlos, 2026-12-19: "sim". The demo was heard and the shots were looked at. Both glue figures were accepted:
`FM_GLUE_MAX` 142.3 → 143.5 and `CLOUD_GLUE_MAX` 87.9 → 89.5, in `tools/cost/render_cost.py`. No `core/budget.h`
line moved. After the change, `make cost` passes (output below).
```
engine FM code:    143.5 cycles/frame x2; recorded 143.5
engine CLOUD code:  89.5 cycles/frame x2; recorded 89.5
make cost: rc 0
```
