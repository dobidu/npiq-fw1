# 03-03 Evidence — the app plays

All runs on 2026-12-13, WSL2.
- **Device:** nothing touched the FM-1. `make app-device` built the package; nothing installed it (M0).

## Final run

| Command | Exit | Key lines |
|---|---|---|
| `make test` | 0 | test_core 69/0, test_ui 84/0, test_seq 115/0, test_kit 26/0, **test_engine 137/0**, **test_live 31/0** on gcc and clang. Probe golden `d065e8d6…` and KIT golden `8f882216…` unchanged; **engine instrument mode = KIT golden** in blocks 1/7/64/256/1 000/4 096/random on both compilers; ui goldens unchanged (5 scenes). Simulator: `stage`, `audio`, `controls` scripts pass; png, audio and controls checks pass |
| `make sanitize` | 0 | every test on both compilers (ASan + UBSan + float-cast-overflow), test_live included |
| `make target` | 0 | core symbols ok (8 objects), ui symbols ok; **`sizeof(npiq_engine)` on the target 12 392 B** (≤ `NPIQ_RAM_ENGINE_MAX` 24 576, static assert) |
| `make app-device` | 0 | fm1-base checks ok; **app RAM code 17 304 B in 26 functions** (`.ram_text` 20 712 B); no 64-bit multiply beside a load, no soft double; "built, NOT installed" |
| `make cost` | 0 | sequencer 28 012 cycles/block = 109.4/frame (× 2 = 99 % of 220); **KIT 302 259 = 1 180.7/frame (× 2 = 89 % of 2 640)**; **render, instrument mode: 379 832 = 1 483.7/frame, × 2 = 2 967 = 100 % of SEQ + KIT + MIX + LIMITER (2 980)** after Carlos's choice (b): per-voice render, then KIT + 180 from FM and CLOUD; probe 204.9/frame, × 2 = 8.4 % of the ceiling |
| `python3 -m unittest` (tools/cost) | 0 | 17 tests: fixed callee, call bound, costliest path, a real loop still needing trips, a dispatch of conditional tail calls |
| budget doc check | 0 | 35 rows match `core/budget.h` |

## Acceptance criteria

| AC | Evidence |
|---|---|
| AC-1 the engine plays the pattern | `test_plays_the_pattern`: 10 s of the demo beat from `npiq_render` equals the sequencer + KIT reference bit for bit in 7 block patterns; `npiq_out_gain(4096) == 1.0f` asserted (`test_unity`). Makefile: `npiq_render --instrument` hashes to the KIT golden `8f882216` in blocks 1/7/64/256/1 000/4 096/random, gcc and clang. Probe golden unchanged. TRACKS 1–3 sequenced (demo: 161 events in 4 s, 58 on the KIT) and silent. n = 0 writes nothing; stopped and idle = exact zeros |
| AC-2 transport | `test_start`/`test_stop`: start at the next block from step 0; a second start sounds the same (KIT noise reseeded, D2); two toggles between blocks leave it as it was (level); stop: no event after it, balls cleared, voices ring out (no cut: equal to the playing render up to the next event); the same stop sample gives the same output in every block size; playheads 0xFF when stopped |
| AC-3 handover (RT-01) | `test_states`: EDITABLE → PENDING → STALE → EDITABLE, each refusal tested; two quick edits both arrive. `test_interleaving`: 10 single-field writes between 1-sample renders; old pattern up to the taking block, new after (new pattern heard from frame 48 209, publish at 44 461), equal to a reference engine with the swap forced at that block. Settings in the pattern: a KIT tune and a RICOCHET edit take effect at the swap. `test_swap_semantics`: DRAG +20 ms published at 93 236; all 36 KIT hits from 5 592 samples later carry it (bound: a step + a chunk). `test_shape_changes`: length 16 → 8 wraps; div 1/16 → 1/8 keeps the grid; DRAG re-clamped at 1/32 |
| AC-4 controls | `controls.txt` (simulator): JITTER to 0, `kit_dev0` 0 → DRAG +10 → **`kit_dev0` 441** (10 ms) → +25 → **1 103**; ten detents in ten frames = exactly +10 (`drag 25`); length 12, div 12; PLAY off → `play 0`, cursors −1; PLAY on → `play 1`; `bands_max 2`; `dropped 0`. `check_app_sim.py controls`: KIT cursor while playing; DRAG +20 ms moves step 8's kick 14 px and hat 9 px; the value then the label; focus to FM shows FM's DRAG 12; no cursor when stopped. A wrong expectation (`kit_dev0 440`) fails the script |
| AC-5 LANES from the pattern | `test_live`: demo at 124 BPM: 22 KIT dots, kick 0, snare +15 ms, hat −8 ms, halo 5 px at LENS 25 and 4 at LENS 50, steps 6/14 half, RICOCHET 4 on step 0; CLOUD time lock +25 ms; FM 5 dots at +12 ms; TAPE −6 ms, fill step half; three instruments on one column in order; a 64-step TRACK at playhead 37 shows page 2, cursor 6; states hollow/mute/RICOCHET 2. **Dot = sound**: 107 hits each at the DEVIATION its dot shows (`npiq_seq_planned_dev` = the scheduler's code). Boot screenshot = `ui_render --scene demo`, pixel for pixel; reference PNGs unchanged |
| AC-6 RT, cost, RAM | Symbol checks host and target pass; render path NPIQ_HOT, helpers NPIQ_INLINE, voices NPIQ_NOINLINE; `tools/ramcode.py` passes. `npiq_kit_trigger`'s `tbh` table removed (if chain; KIT golden unchanged) and estimated: `npiq_kit_hit` 448 cycles on its costliest path, at most 5 a voice. Event bounds: 55 a chunk, 40 on the KIT, 5 on a voice, derived in `core/engine.h` with a static assert on the step; worst case 7 867 events in 10 s, 0 dropped, 0 late after start, at most 11 a chunk (8 KIT, 3 a voice). sizeof 12 392 B, RAM code 17 304 B. RT review below: **approved with S3**. **Cost: 2 967 of 2 980 (× 2)** after the per-voice render and the line move (RT-07 closed) |
| AC-7 Carlos plays it | **approved** at the checkpoint (2026-12-13), `make demo-app`: play.wav and 7 STAGE shots. The budget decision taken there: (b), below |

## Negative checks (mutations, each restored after)

| Mutation | Caught by |
|---|---|
| the render reads the writable buffer | test_engine: 5 failed (test_states first) |
| `npiq_edit_begin` allowed in STALE | test_engine: 1 failed (an edit lost after two quick publishes) |
| a publish without ack accepted | test_engine: 5 failed |
| a stop taken after the first chunk of a call (decided mid-block) | test_engine: 22 failed (block-size dependence) |
| the event buffer at 10, below the observed maximum 11 | test_engine: test_worst_case (dropped) |
| the panic never taken | test_engine: 6 failed (test_panic) |
| the swap without pointing the KIT at the new settings | test_engine: 2 failed |
| the LANE's DEVIATION held at a whole step instead of half | test_live: test_dot_is_sound |
| a controls expectation off by one sample | simulator: "FAIL expect kit_dev0 == 440, got 441" |
| no choke in the open hat's run (per-voice render) | test_engine: test_dense_kit, 7 failed |
| the open hat's run before the closed hat's (voice order) | test_engine: test_dense_kit, 7 failed |
| the counting sort not stable (two open-hat entries swapped) | test_engine: test_dense_kit, 5 failed |

## RT safety review (/rt-safety-reviewer)

Entry: `npiq_render` (audio interrupt, fm1-base `app_render`, 8 KiB stack), instrument mode. Graph:
`take_pattern` (`npiq_kit_use`), `take_transport` (`npiq_seq_restart` → `npiq_clock_set_bpm`, `npiq_clock_restart`;
`npiq_kit_reseed`; `npiq_seq_stop`), `take_panic` (`npiq_kit_silence`), `instrument_chunk` (`npiq_seq_block` and
its 03-01/03-02 callees, `npiq_kit_render_add`, `npiq_kit_trigger`, `npiq_out_block`). All source in the repo; no
black box. UI side: `npiq_edit_*`, `npiq_transport`, `npiq_panic`, `npiq_set_bpm`, `npiq_live_pattern`.

| Section | Result |
|---|---|
| A. Forbidden | No allocation, lock, wait, I/O, printf, flash or OS call in the graph (source read; symbol checks host and target; deny list incl. memcpy/memset). No pattern copy on the audio path (`npiq_pattern_copy` only in `npiq_edit_sync` / init, main loop). Every loop bounded: chunks of 256, events ≤ 55, 8 voices, 4 TRACKS |
| B. Contracts | n = 0 returns before the handover; any n split into ≤ 256-frame chunks; block-size independence tested 1…4 096 + random; the mix is zeroed as it is put out; output in range (out stage) |
| C. Shared state | One writer per word, all `volatile` and single aligned words; the render runs to completion between UI instructions (one core, ISR). Barriers: the pattern's stores before `published++`; the swap before `ack`. RT-05 (found, fixed), RT-06 (found, fixed) below. RT-01 **closed** |
| D. Numeric | Mix buffer zeroed each chunk; KIT subnormals handled in 03-02 (RT-02, 0 subnormals in blocks 1/256/1 000); no large reset in the callback (`npiq_kit_silence`: 8 voices × 7 fields) |

RT-01 [S3] (from 03-01/03-02) settings written field by field under the render — **closed**: every setting lives
in `npiq_pattern` and reaches the render only through the handover (AC-3 tests, mutations above).

RT-05 [S1] app/npiq/app.c `app_panic` — re-initialised the engine (`npiq_init_instrument`, a 12 KB zeroing loop)
from the main loop, while fm1-base still runs the audio interrupt (it stops audio after `app_panic`:
`main_fm1.c` update path, `plat_restart`). The interrupt could render a half-zeroed engine (`seq.pat` NULL → a
fault during an update).
  Rule: 20 §C (shared state needs a lock-free handover; Bencina 2011, "Time waits for nothing").
  Fix (730d9f8): `npiq_panic` — `play_req = 0`, barrier, `panic_req++`; the render, at its next call, stops and
  fades every KIT voice over 32 samples (`npiq_kit_silence`). `test_panic`: silent within 32 frames in 6 block
  patterns, stopped, patterns untouched, plays again.

RT-06 [S3] core/seq/seq.h `bpm_pending` — written by the UI (`npiq_set_bpm`), read twice per block by the render,
not `volatile`. Fix (730d9f8): `volatile`, read once a block into a local.

RT-07 [S2] deadline — the composed estimate was 110 % of the lines × 2. Carlos chose (b) at the checkpoint: make it
cheaper, then move the rest. The KIT now renders voice by voice, each cut only at its own hits (slices 41 × 661 →
53 × ~110 cycles), each voice its own function (no chunk loop); 1 544 → 1 484 a frame. Then `NPIQ_CYC_KIT`
2 460 → 2 640, FM 320 → 230, CLOUD 260 → 170, reason in docs/BUDGETS.md. Now 2 967 of 2 980: **closed**. A
new engine-side bound: `idx[]` sized 2 × NPIQ_ENGINE_EV_MAX, so no sorting overflow whatever the events.

Count: S1 1 (RT-05 fixed), S2 1 (RT-07 closed), S3 1 (RT-06 fixed); RT-01 closed.
Verdict: **approved with S3**.

## Deviations from the plan

| ID | Deviation | Why |
|---|---|---|
| D1 | `npiq_init_instrument` takes the pattern as a 4th argument (NULL = defaults) | the app and the tests start from a pattern without a first publish |
| D2 | the KIT's noise is reseeded at each start | two starts must sound the same (AC-2); the noise RNG ran on |
| D3 | a RICOCHET ball's shape is read when it is thrown (emit), not when its hit was scheduled | the ball exists only from the hit; equal for queued hits within one block |
| D4 | transport and handover taken once per render call, not per chunk | a call is the block; the block-size tests pin it |
| D5 | extra words `kit_hits`, `inst_dev[8]` | `kit_dev` alone is ambiguous with JITTER and per-instrument DRAG (D9) |
| D6 | `npiq_edit_view` added | the UI needs the newest pattern in every handover state |
| D7 | the cursor field is 0 = none / column + 1, not 0xFF | zero-initialised LANES keep the five reference PNGs |
| D8 | `UI_NOTES_MAX` 128 | a 16-step KIT page can hold 16 × 8 dots |
| D9 | the controls check uses `kit_dev0` (kick) with JITTER 0 | the plain last-hit word changes with every instrument |
| D10 | JITTER's halo capped at 5 px | it stays in its 12 px column (horizontal halo since 02-03) |
| D11 | the engine cuts the KIT's render only at KIT events | TRACKS 1–3 make no sound yet; fewer slices (cost); same output |
| D12 | `npiq_out_block` (one call a chunk) in place of `npiq_out_sample` per sample | cost; same samples |
| D13 | `npiq_panic` and `npiq_kit_silence` added; `app_panic` no longer restores the boot pattern | RT-05: a re-init under the interrupt is unsafe; panic means silence |
| D14 | `tools/cost` gains fixed callee costs, per-call-site bounds, a costliest-path rule, and `render_cost.py` | the render cannot be walked as one loop (per-frame) any more |
| D15 | `npiq_clock_restart` added; `npiq_kit_use`/`npiq_kit_reseed` inline; `clamp_bpm` inline | RAM code may not call flash code and the reverse (device link) |
| D16 | the sequencer's `SEQ_LOOP_TRIPS` re-mapped (11 loops; two merge back edges now share a header) | the refactor moved code; same bounds, 28 012 vs 27 914 cycles |
| D17 | the engine renders the KIT voice by voice (counting sort of the KIT's events by voice; `npiq_kit_hit`/`npiq_kit_choke`; one out-of-line function a voice); `test_dense_kit` added | Carlos's choice (b) for RT-07; same sound bit for bit, both goldens unchanged |
| D18 | CPU lines moved: KIT + 180, FM − 90, CLOUD − 90 | the remainder after (b), Carlos's choice; phase 4 plans FM and CLOUD against the smaller lines |
| D19 | `npiq_kit_render_add` now calls `npiq_kit_render_voice` per voice (host and tests only on the audio side) | one copy of each voice's code |
