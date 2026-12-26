# 07-01 Evidence

## Golden prediction (written before any core edit)

Changes:
- `npiq_track_signal`: `pad[3]` → `mute` + `pad[2]` (size 8). `npiq_mix_gains`: a block with mute != 0 takes the
  OFF level (L, R, echo and reverb gains exactly 0); the existing target compare and NPIQ_MIX_RAMP ramp carry it.
- `npiq_track_pitch`: `pad[2]` → `int8_t cents` + `pad` (size 16). `npiq_vpitch_cfg` copies `tp->cents` into
  `npiq_pmod_cfg.off` (former `pad[0]`) whatever `own` is. `npiq_pmod` gains `float off` (from `npiq_pmod_set`).
  The tick: `b = base + drift_b + v + off` (off added last). The note jump: `b = a = target + drift_b + off`. The glide
  start: `base = cur - drift_b - off`.
- Sounding notes: follow a cents change at the next control tick (32 samples), ramping linearly in cents over that
  tick as every other pmod change does (M2).
- core/seq/scene.[ch]: UI side only; the render never calls it.

Prediction:
1. Every existing golden (fixture, kit_beat, fm_beat, cloud_beat, pitch_beat, sound_beat, mix_beat, wear_beat, fx_beat,
   pump_beat, tape_beat, tape_slices, tape_glitch, cloud_demo, every UI PNG) is **byte-identical**: in all of them
   mute = 0 and cents = 0, so the mix gains are the same floats, and `x + 0.0f` is `x` for every x except -0.0f
   (which becomes +0.0f; the pitch increment and the ramp give the same values for both).
2. `sizeof(npiq_engine)` grows by 8 pmods × 4 B = 32 B (FM 6 voice slots, CLOUD 2): 24 532 → 24 564 on the host,
   within NPIQ_RAM_ENGINE_MAX 24 576 (12 B left). If the target's size crosses the line: stop, report (M1).
3. Cost: one float add per voice per control tick (1/32 of a sample) and one compare in mix_gains per call: under 0.1
   cycle a frame on any line. The cost lines are checked after the code (M1).
4. No new nonlinear path: a gain to 0 on the existing linear ramp; a pitch offset on oscillators already audited at
   any pitch in MIDI 0..127 (the vpitch clamp still holds the note).

## Task 1 results so far (before the M1 stop)

- **Prediction 1 held:** with mute and cents in core, every existing golden is byte-identical under gcc and clang
  (fixture, kit/fm/cloud/pitch/sound/mix/wear/fx/pump beats, tape_beat/slices/glitch, cloud_demo, UI).
- **Deviation from the prediction's mechanism (M1, cost):** an add in the pmod tick put the FM pool at 849.1 against
  the 848.6 waiver; an add at the pool's note-on at 848.7. The cents now ride the note's event (core/engine.c
  route_put / route_live add the TRACK's cents from the live pattern) and `npiq_pmod_set` moves a sounding note's
  base and target by a change (it follows from the next tick). Cost: FM pool 848.6 (= waiver), engine FM code 123.1
  of 143.5, CLOUD pool 931.6 of 948.0, engine CLOUD code 69.2 of 89.5, KIT + SEQ 3 062.7 of 3 063. scene_beat
  regenerated before any commit (fb34ee15).
- `sizeof(npiq_engine)` on the target 24 564 of 24 576 (prediction 2 held); tests/sizeof_engine.c accounts the 32 B.
- clang 4.0.1 turned three struct copies into memcpy calls (vpitch_cfg, scene take's copy loops, the demo's
  `*b = *a`); rewritten field by field.
- Tests: test_scene (140 checks, incl. the engine bars: events per bar equal to the never-morphed beat), test_mix
  test_mute, test_pitch_track test_cents, test_tape test_mute_records. make test (gcc, clang), sanitize, target,
  app-test, app-device: rc 0.

## M1 stop: RAM code over its line

`.app_ram` **45 756 B** against NPIQ_RAM_RAMCODE **45 568** (was 45 464; +292 B, 188 B over). Per function:
npiq_pmod_set +64, route_seq_note +48, pitch_apply +42, pitch_take +30, route_live +26, route_chunk +26,
npiq_pmod_cfg_clamp +20, npiq_pmod_init +12, npiq_mix_set +12, npiq_mix_gains +10, npiq_track_pitch_same +8,
npiq_fm_voice_init +6, npiq_render +4. SRAM free 9 872 B (was 10 192; 8 192 kept spare). Waiting for Carlos.

**Decision (Carlos, 2026-12-26):** NPIQ_RAM_RAMCODE 45 568 → 46 080 (+512); 324 B left. core/budget.h, docs/BUDGETS.md.

## Task 1 close

- After the line was raised: RT review RT-01 (a pattern written without the setter: the note's cents clamped as the
  pmod's copy is, `route_cents`) fixed with a test; RT-02 (a comment moved) fixed; RT-03 (a cents change jumps the
  held pitch by the difference, phase continuous, no click) is the design: a morph in steps of 1 % moves at most 1 cent.
  Verdict: **approved with S3**, S3 items closed. Nothing on the audio path allocates, locks, does I/O or calls libc;
  scene.c is XIP and called only between render calls (host/render.c, the app's UI side).
- route_live's cents were dead (live notes reach the pool through route_put, which adds them): reverted.
- `.app_ram` **45 784 B** of NPIQ_RAM_RAMCODE 46 080 (296 left). Cost unchanged: FM pool 848.6 (waiver 848.6),
  engine FM code 123.2, CLOUD pool 931.6, engine CLOUD code 69.4.
- Mutants: tests/mutate_scene.py **35 of 35** (one equivalent mutant left out and noted: the mask of the mutes'
  stray bits, which apply never reads). New tests caught the three first misses (test_pitch test_off: the offset's
  clamp and a glide that lands on target + offset; test_pitch_track: a live note's cents, raw 99 clamped to 50).
  Every older script: scene.c added to their core lists (demo.c needs it), engine_pitch's own pattern updated to the
  field-by-field vpitch_cfg; all caught (cloud 20, engine_cloud 17, engine_fm 18, engine_pitch 20, engine_sound 18,
  fm 26, fx 43, live_tape 16, mix 33, mts 20, pump 35, scope 32, tape 133, wear 27).
- Deviation kept (stated in the prediction): the cents are added after the vpitch clamp, so a note can reach MIDI
  127 + 50 cents.
- make test (gcc, clang), sanitize, target, cost, app-test, app-device: rc 0.

## Task 2 (app and UI)

- The SCENES live in the app (`scn[2]`, `morph`): the source of truth for DRAG / JITTER (TRACKS, KIT instruments),
  cents, WEAR and mutes. Controls write the nearest SCENE (M3); the handover applies them last, after any whole
  PITCH / SIGNAL / master block (M4) and after a div or length change, then holds DRAG within half a step (M5).
  The dead `pitch[]` is gone: PRESETS writes cents on FM / CLOUD only.
- steps.c: OP5 / OP6 -> scene_req; REC + OP1-OP4 -> mute_req, no focus / step / hold change (M6); REC + OP5 / OP6
  nothing. keys.c: REC + OP1-OP4 -> mute_req, no note, never arms. tests: test_steps test_scene_keys, test_keys
  test_rec additions.
- STAGE page 2 (HOME on the STAGE; S5: HOME elsewhere opens page 1): KNOB 1 morph, label `morph` (ui/strings.h),
  bar; status band scene_b / mute_mask; muted LANE points UI_DOT_MUTE (S2).
- app/npiq/tests/scenes.txt (in make app-test): boot A = B, page 2, the morph, the edits at 30 and 80 landing in A
  and B with the pattern at the lerp (drag 155 / 90, cents 7 / -14, wear 14 / 12), mutes in STEPS and KEYS, the 50 %
  switch, OP5 / OP6, M5 (124 bpm: 60.5 ms half step, 40.3 at the triplet, back to 60.5), KIT instrument on TIME, M4
  (PITCH first turn, SEL + LFO, SEL + EDIT keep -20 cents), S5. controls.txt: PRESETS on the KIT now expects 0.
- UI golden: two new scenes (stage2-morph, stage-scenes); the other 34 byte-identical.
- make test (gcc, clang, with the UI golden), sanitize, app-test, ui-rules, target, app-device: rc 0. `.app_ram`
  45 784 B (unchanged by Task 2: app code is XIP). emu-smoke under `unshare -rn`: pass (screen identical to
  ref_demo, audio correlation 1.0000), a hint only.
