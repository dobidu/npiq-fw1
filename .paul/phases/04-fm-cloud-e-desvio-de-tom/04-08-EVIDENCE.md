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
