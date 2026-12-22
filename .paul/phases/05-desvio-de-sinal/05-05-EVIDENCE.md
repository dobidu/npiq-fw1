# 05-05 EVIDENCE — the SIGNAL screen, the scope tap, the manual PUMP hit

Host runs, 2026-12-21, branch phase-1-recon. Nothing installed on the FM-1 (`make app-device` builds only).

## Runs

```
make test rc=0            (gcc and clang; every audio golden and the 18 old scenes unchanged; 24 scenes)
make sanitize rc=0        (test_scope in sanitize-one)
make target rc=0          (core symbols ok; sizeof(npiq_engine) 24456 on the target)
make cost rc=0            (SCOPE reported, not a gate)
make ui-rules rc=0
make app-test rc=0        (signal.txt and check_app_sim.py signal added; stage/fm/cloud audio comparisons pass)
make demo-app rc=0        (signal_demo.txt: build/demo-app/signal_demo.wav, signal-demo-*.png)
make app-device rc=0      (build only, nothing installed)
unshare -rn make emu-smoke rc=0  (screen as ref_demo; audio correlation 1.0000 at lag 1709; a hint)
```

## Goldens (make test)

Unchanged, gcc and clang: core d065e8d6, kit 8f882216, fm_beat 0e87274d, cloud_beat 4ce52326, cloud_demo 03313963,
pitch_beat 66e60cb9, sound_beat f9cbb208, mix_beat 2010241f, wear_beat 605a4d60, fx_beat c14492f1, fm aeb52a04,
cloud 981c5389, pump_beat a77518bb; the 18 old UI scenes (their hashes in `tests/golden/ui/ui.sha256` untouched).

New UI scenes (`make golden-ui GOLDEN_UPDATE=1 REASON="05-05 SIGNAL scenes"`, the six lines only added):
`tests/golden/ui/signal-p1.png` (WEAR 0: flat), `signal-p1-wear.png` (WEAR 100, the residual past ±6 %),
`signal-p1-sel.png` (the echo LAYER), `signal-p2.png` (the plunger), `signal-p2-sel.png` (key and reverb LAYER),
`signal-off.png` (PUMP off on the KIT). Each comes from the PUMP demo rendered through core/ with the scope on
(`host/ui_render.c` `signal_scene`).

## Tests

- `test_scope` 73 checks (Task 1, then three added after the first mutant run):
  - attach (NULL refused and detaches, zeroes, off);
  - identity: WEAR and PUMP demos, output bit for bit with and without the scope, blocks 1/7/64/256/1000/random;
  - splits: rings, index and phase equal to block 256's at every split;
  - worn = the output (±1) at unity MASTER, on the WEAR demo and on the loud mix with the limiter at work (clean past
    32 000 there);
  - clean is before WEAR: the WEAR demo's clean rings are identical with every WEAR stage off, its worn rings are not;
  - clean = worn at −20 dB with the FX off;
  - saturation at both +32 767 and −32 767, never −32 768;
  - index and off (256 → 64; 7 → 66, phase 1; 1 → 66, phase 0; off touches nothing).
- `test_ui` 765 checks (+ `test_signal_helpers`: `ui_scope_px` at every LENS, rounding, over-range both ways;
  `ui_pump_stroke` ends and clamps; `ui_scope_lens_for` edges. `test_signal_screen`: bands in bounds, the ZERO-LINE in
  GRID, a residual column at its px, the over-range mark in TEXT, a flat residual is only the ZERO-LINE, the piston
  at depth 0 and 100).
- `test_live` (+ `test_signal_scope`: keep at 0, 64, 65, 300 entries and across the index's wrap; the snap of the
  newest 192 entries, its wrap and saturation; the LENS held a second both ways. `test_signal_echo_ruler`: every
  position round-trips, the seam 1bar → 0 ms is one detent, both ends hold).
- `test_keys` (+ FX held: no note, the key-up still goes out), `test_steps` (+ `test_fx_layer`: no step, focus or type
  while FX is down; a key held from before FX still releases its toggle).
- Simulator `app/npiq/tests/signal.txt` (in `make app-test`), checked by `check_app_sim.py signal`: FX opens page 1,
  lit, scope on; SEL's labels; page 2, scope off; every knob on both pages and both LAYERS through the handover; the
  key wraps; the echo ruler's ends and seam; the focus change; ALGORITHM on SIGNAL and on the STAGE (one master
  value); playing with WEAR 60: 16 residual redraws in 2 s (≤ 8 a second), none torn, the curve moving; bands_max 2;
  band 5 redrawn within 3 frames of a PLAY while a knob turns every frame for 2 s; FX's LAYER on the STAGE in STEPS
  (hit asked, white key 1 lit alone, no step toggled, no hold, no screen at release), FX + a quick key, FX in KEYS
  (no note pushed), a long FX hold opens nothing, a tap opens SIGNAL.

## Mutants

```
mutate_scope rc=0 25 of 25 caught
mutate_cloud 20/20, mutate_engine_cloud 17/17, mutate_engine_fm 18/18, mutate_engine_pitch 20/20,
  mutate_engine_sound 18/18, mutate_fm 26/26, mutate_fx 35/35, mutate_mix 25/25, mutate_mts 20/20,
  mutate_pump 35/35, mutate_wear 27/27
```

The first mutate_scope run missed 3 (clean tapped after WEAR, worn before the limiter, saturation at 32 000 on one
side): `tests/test_scope.c` gained `test_clean_before_wear`, `test_worn_after_limiter` and the two-sided saturation
check; rerun 25 of 25. mutate_fx had one anchor on the old `fx_run` → `wear_run` adjacency (an ERROR of the script,
not a pass); the anchor now includes the scope tap between them, rerun 35 of 35.

Not mutated: the index's store after the ring data (only the UI thread can see the order; a single-threaded host
test cannot): see the RT review.

## Sizes (make target, make app-device)

```
npiq_engine on the target: 24456 B of 24 576 (was 24 452): 120 B left; host exactly 24 576
  (seed and mode moved into 64-bit alignment holes, found with gcc -Wpadded)
npiq_scope: 1036 B (app .bss)          ui_signal: 640 B          ui_stage: 3384 -> 4024 B (host)
ok    app RAM code (.app_ram): 44928 B, 149 functions, 149 with the RAM code they call (.ram_text 48336 B in all);
      calls out of RAM or through a pointer allowed in bus_chunk, cloud_begin, cloud_chunk, npiq_render (ram_code_allow)
ok    image 235164 B; SRAM 198752 B of 475136: RAM code 48336 B, .data+.bss 118844 B, pool 31572 B; free 276384 B
built, NOT installed: installing waits for M0
```

- `.app_ram` 44 928 B against `NPIQ_RAM_RAMCODE` 45 056: **128 B** left (was 44 872): the two tests and FAR calls in
  `bus_chunk`; `scope_tap` itself is XIP. The S5 stop rule did not trigger.
- `.data+.bss` 116 660 → 118 844 B (+2 184: the scope 1 036, `ui_signal` 640, the `want` blocks and `ui` fields).
- The rings (1 036 B) are taken from `NPIQ_RAM_FREE` 6 144; no budget line moved.

## Cost (make cost, SCOPE part)

```
SCOPE, one block of 256 (attached and on: scope_tap x 2, 64 entries each, 1527 cycles a call; docs/CORE.md "Scope"):
  3054 cycles a block, 23.9 cycles/frame x2 (reported, not a gate: only while SIGNAL page 1 is shown)
whole instrument render x2: KIT + SEQ 3062.0 + FM 970.2 + CLOUD 999.4 + MIX + LIMITER 360.6 + WEAR 1135.0 + FX 959.1
  + PUMP 453.1 + SCOPE 23.9 = 7963.2 cycles/frame against 4496 (177 %): over (reported, not a gate: M0 decides)
```

`bus_chunk`'s own code grew by the two `on` tests: MIX + LIMITER 360.3 → 360.6. KIT + SEQ 3 062.4 → 3 062.0 (layout).
`mix_part` counts `scope_tap` at 0 inside `bus_chunk` (its own line). Off: one test a chunk, no FAR call.

## The residual against the WEAR macro (audit S1)

The demo beat (FM keys, CLOUD warm), master WEAR macro 0 … 100 with every stage following it, 9 s after 1 s of
warm-up, every scope entry (a scratch program linked against `build/gcc/core`, not kept):

| WEAR % | residual RMS | residual / clean (dB) | residual peak |
|---|---|---|---|
| 0 | 0.0 | −∞ | 0 |
| 10 | 24.4 | −36.7 | 305 |
| 20 | 112.4 | −23.5 | 2 000 |
| 30 | 255.8 | −16.3 | 1 961 |
| 40 | 926.7 | −5.1 | 3 938 |
| 50 | 3 171.5 | +5.6 | 10 885 |
| 60 | 3 225.2 | +5.7 | 11 386 |
| 70 | 4 069.6 | +7.7 | 14 431 |
| 80 | 5 566.8 | +10.4 | 21 798 |
| 90 | 7 414.5 | +12.9 | 26 531 |
| 100 | 5 416.6 | +10.2 | 20 891 |

Saturation, rate and bits (0–40 %) grow the residual smoothly to −5 dB under the signal. Between 40 and 50 % it
jumps by 10.7 dB to above the signal: wow/flutter enters at 45 % (docs/WEAR.md) and its delay line sits at
`NPIQ_WEAR_WOW_D0` = 48 frames (1.1 ms), so from there worn − clean is mostly the signal against itself 1.1 ms
later. At 100 % the compressor (65–100 %) lowers the worn level, so the residual drops. Checkpoint question 6.

On the screen the residual is a 17 ms window, so it follows the hits: sampled every 37 ms at WEAR 60, the clean
window's peak ran 1 … 5 161 and the residual's 29 … 2 850.

## ALGORITHM in the old scripts (audit S3)

Scripts that turn ALGORITHM without SEL held: **controls.txt** only (`spin ALGO 12`, then `expect wear 12`, which now
reads the master macro and still passes). controls.txt records no audio, so no `check_app_sim.py audio` comparison
depends on it; the three audio comparisons (stage, fm, cloud) passed unchanged. Every other ALGORITHM turn in the
scripts is under SEL (the factory patch or the focus instrument).

## RT review (scope_tap, its calls in bus_chunk, the rings shared with the UI)

Checklist of /rt-safety-reviewer (sections A–D), audio entry `npiq_render` → `bus_chunk` → `scope_tap`:

- A (forbidden): no allocation, lock, I/O, printf, libc or libm (`check_core_symbols`, 24 target objects). The
  float → int16 conversion is the echo line's pattern (clamp, then `(int16_t)(int32_t)`): no new libgcc helper. NaN
  is tested before the cast (the cast of a NaN is undefined). No writable global; the scope struct is the app's.
- B (contracts): any n including 0 (the loop starts at the carried phase; ≤ 64 entries a chunk); the mix is only
  read (`test_identity`: bit for bit at every split; the mutant that writes it is caught); block independence of the
  rings (`test_splits`).
- C (communication): the UI writes `on` (one word, one writer) and reads `n`; the render writes the rings and `n`,
  `n` last. Both are `volatile`, so the compiler keeps the index store after the ring stores. The UI's copy is
  torn-safe by the index (docs/UI.md).
- D (numeric): saturation at ±32 767 (no −32 768, no wrap), NaN → 0.
- RT-01 [S3] `core/engine.c` `bus_chunk` → `scope_tap`: a RAM function calling XIP through `NPIQ_FAR` in the audio
  path (only while SIGNAL page 1 is shown). The XIP cache misses are not in the cost model. Correction: none now; M0
  measures (listed for the calibration with `pump_take`).
- RT-02 [S3] `app/npiq/live.c` `live_scope_keep`: the window test `n1 − n0 ≤ 64` is exact only because the render
  preempts the UI on one core and finishes each call before the UI resumes (every write the copy can meet is
  published in `n1`). If the render ever ran beside the UI (a second core), a write in flight could go unseen.
  Correction then: keep the copy only when `n1 == n0` and the window is at least one chunk older than `n0`. Noted in
  docs/CORE.md; HANDOFF §4 keeps one core.
- RT-03 [S3] `on` is read twice a chunk; flipped between the two reads the rings disagree for one chunk. On one core
  the UI cannot run between them. Harmless either way (one residual frame).

Verdict: **approved with S3**. Black boxes: none (all code is ours).

## Deviations from the plan

1. **The scope API** takes an app-owned `npiq_scope *` (on, index, phase, both rings) instead of
   `(clean, worn, n)`: the host engine had 0 B of room, so the engine holds one pointer (+4 B on the target, not
   ≤ 16 B of words). There is no `n` to get wrong, so attach refuses only NULL (which also detaches). The
   "attach accepting a wrong n" mutant became three attach mutants (left on, old rings kept, NULL keeps the old one).
2. **`seed` and `mode`** moved inside `npiq_engine` to fill 64-bit host alignment holes (no behaviour change; every
   golden unchanged).
3. **NaN guard** in `scope_tap` (not in the plan).
4. **The saturating helper** is the echo's pattern written in `scope_tap`, not the function: `fx_line_q` is
   file-local to `core/fx/echo.c` and scales by `NPIQ_FX_SCALE` (±2.0 full range).
5. **`live_signal`** takes the four blocks as the knobs show them (`cur_sig`, `cur_master`, `cur_fx`, `cur_pump`)
   instead of the pattern, so a pending edit shows before its handover.
6. **Page 2's band 4** uses the short labels atk / rel and three columns (`attack` and `release` do not fit beside
   their values).
7. **The live marks** are kept by `signal_frame` in `app.c`, not by `live_scope_copy` (named `live_scope_snap` +
   `live_scope_keep`: the copy and the test are separate pure functions, both tested).
8. **Mutants**: 25 instead of the 12 listed; "index advanced before the data" is replaced by "index advanced by the
   clean call too" and "index one short" (the order itself is the RT review's).
