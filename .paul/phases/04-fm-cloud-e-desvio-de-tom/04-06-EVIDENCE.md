# 04-06 EVIDENCE: the CLOUD in the engine and the app

## Task 1: the CLOUD in the engine

Skills loaded before Task 1: /dsp-implementer, /rt-safety-reviewer.

### Step 1: the pool alone (audit, AC-3)

`npiq_engine` holds `npiq_cloud` (V = 2), its out buffer and `cloud_patch_req`. It is initialised with the OFF patch
and nothing is routed. Results of `make test` (gcc and clang):

| Golden | Result |
|---|---|
| core | d065e8d6 ok |
| KIT | 8f882216 ok, at blocks 1 7 64 256 1000 4096 random |
| fm_beat | 0e87274d ok, at blocks 1 7 64 128 1000 random |
| cloud_demo | 03313963 ok |
| UI | 9 scenes ok |
| fm hash | aeb52a04 |
| cloud hash | 981c5389 |

The app's unity build (`app/npiq/units/core_unit.c`) now also includes cloud.c, cloud_saw.c and cloud_patches.c. The
file-local macros are undefined between units, as fm.c already required.

### Step 2: shared routing (AC-5)

There is one routing for both TRACKS. Its functions are `route_live`, `route_put`, `route_offs_until`,
`route_seq_note`, `route_chunk`, `route_mix`, `off_find` and `off_drop`. Each TRACK has its own `npiq_route`:
`fm_r` and `cloud_r`.

Both pools take `npiq_vev`, the event type in the new `core/voice/vev.h`. `npiq_fm_event` and `npiq_cloud_event`
are typedefs of it, so no cast and no aliasing is involved. The enums keep their names and values (see D1).

| AC-5 condition | Result |
|---|---|
| fm_beat unchanged | **0e87274d** at every block size, gcc = clang |
| FM engine code ≤ FM_GLUE_MAX 142.3 | **138.9**, smaller than before. Codegen: in `npiq_route` the small fields come first, `out` last. |

Both conditions hold, so the code is **shared, not copied**.

The FM's own routing behaviour is unchanged:
- `tests/test_engine_fm.c` passes, with only field names changed (`fm_r.*`).
- `tests/mutate_engine_fm.py` was re-pointed to `route_*`. The same 18 mutants apply, and all 18 are caught.
- A pattern that no longer applies, or a mutant that does not build, is now reported as ERROR. Before, it was a
  SKIP.

How the CLOUD's own calls are placed:
- The render calls `pools_begin` and `pools_chunk` once each, as it called `fm_begin` and `fm_chunk` before.
- Live notes for TRACKS 1 to 3 go through `pools_live`.
- The CLOUD's routing state sits after the FM's in the struct.
- What these three calls add is counted as the CLOUD's code in `make cost` (D2).

### Tests (`tests/test_engine_cloud.c`; gcc, clang, sanitizers)

11 tests, 60 434 checks, 0 failed:

| Test | AC | What it shows |
|---|---|---|
| test_factory | – | the 5 CLOUD patches are in range |
| test_default_silent | AC-3 | default patch = OFF. CLOUD steps on with OFF render the same as CLOUD steps off (400 chunks, 0 samples differ) |
| test_events_match_sequencer | AC-1 | 40 random patterns (DRAG, JITTER, RICOCHET, every divisor, 60–300 BPM, FM and KIT playing): **3 359 events** equal to a reference built from `npiq_seq_block`. The reference covers the sample, the type, the note, the velocity, gate = 2 × ⌈½ step⌉ from the note's own sample, and offs after ons at one sample. Bounces are retriggers. 0 forced, 0 dropped. |
| test_handover_and_counter | AC-1, AC-4 | WARM, 4 back-to-back steps: 18 gate offs land 1–2 samples after the next note-on. `cloud_r.notes` = note-ons given (19). |
| test_pending_full | AC-1 | full table (4 older notes): the newest note is released at once, `offs_forced` = 1, and no older note is released |
| test_live_and_ownership | AC-2 | key down sounds in the call that takes it; key up releases; a stray key-up does nothing; a step on a held key retriggers and stays live; the sequencer's note ignores a key-up; a key-down takes it over; live cap 3 a call, the 4th waits |
| test_fm_cloud_independent | AC-2 | note 60 live on the FM and stepped on the CLOUD: the owners stay separate; the CLOUD gate never releases the FM's note; neither TRACK's key-up touches the other's note |
| test_live_burst | AC-2 (audit) | 8 FM + 8 CLOUD live notes: interleaved, taken in 3 calls; grouped, in 5 calls. All 16 sound, each TRACK in order, no stamp lost (D3). |
| test_stop_panic_handover | AC-4 | stop: one gate off at sample 0, the held key sounds on; a patch change does not cut; the same patch is not set again; an unknown patch is ignored; panic: silent after 32 samples, owners and gates cleared |
| test_seed_and_transport | AC-1 (audit) | play / stop 100 calls / play: same seed gives the same output bit for bit; seed + 1 differs |
| test_worst_bound | AC-4 | 1/32 at 300 BPM, JITTER 100 %, RICOCHET 16 on every step, 3 keys a call, 20 000 calls: at most 7 events a chunk (bound 12), 0 forced, 0 dropped, 0 refused |

### Goldens (AC-3)

Every earlier golden is unchanged, on gcc and on clang (`make test`):

| Golden | Result |
|---|---|
| core | d065e8d6 |
| KIT | 8f882216, at every block size |
| fm_beat | 0e87274d, at every block size |
| cloud_demo | 03313963 |
| UI | 9 scenes |
| hashes | fm aeb52a04, cloud 981c5389 |

The new golden is **cloud_beat 4ce52326…**: `npiq_render --instrument --fm-patch 4 --cloud-patch 1 --seconds 10`.
- It is the same on gcc and clang.
- It is the same at blocks 1, 7, 64, 128, 256, 1000 and random.
- `make golden-cloud-beat` refuses a second run without `GOLDEN_UPDATE=1 REASON=…`. This was checked.
- `git diff tests/golden/` shows only `cloud_beat.sha256` added, plus its history row.

### RT review (/rt-safety-reviewer): the engine's new CLOUD path

Entry point: `npiq_render` (the audio interrupt).

New call graph:
- `pools_begin` calls `fm_begin` and `cloud_begin`. `cloud_begin` calls `npiq_cloud_all_off` and
  `npiq_cloud_set_patch`, which calls `npiq_cloud_prepare` and `npiq_pmod_set`.
- `take_notes` calls `pools_live`, which calls `route_live`.
- For each chunk, `pools_chunk` calls `fm_chunk` and `cloud_chunk`. Each calls `route_chunk` (which calls
  `route_seq_note`, `route_offs_until`, `off_find`, `off_drop` and `route_put`), then its pool's render, then
  `route_mix`.

The pool side was reviewed in 04-04 (RT-01 to RT-03). No black boxes.

**A. Prohibited operations.**
- No allocation, lock, I/O, printf or libc. `check_core_symbols` passes on host and pi32v2 (16 objects).
- `route_forget` and `route_stop` store 4 words each and contain no loop, so no `memset` can be generated.
- Every loop is bounded by a constant:
  - live notes ≤ `NPIQ_ENGINE_FM_LIVE_MAX` (3);
  - the event scan ≤ `NPIQ_ENGINE_EV_MAX` (63);
  - the pending table ≤ 4, so `route_offs_until` is at most 4 × 4;
  - `route_mix` ≤ 256;
  - `npiq_cloud_set_patch` and `npiq_cloud_all_off` loop over V = 2.

**B. Contracts.**
- n = 0 returns before any work.
- The out buffer is `e->cloud_r.out`, in the engine, outside the pool (RT-01 of 04-04). It is zero at init and
  re-zeroed by `route_mix` as it is read.
- Variable block size: cloud_beat is identical at 7 block patterns.
- `npiq_cloud_set_patch` runs only in `cloud_begin`, at a call's start, and only when the index changed: at most
  once a block (RT-02 of 04-04 holds). Its cost is counted (`make cost`, BEGIN 11.1).
- The CLOUD event bound is proven at compile time: live + sequencer + pending = `NPIQ_CLOUD_EV_MAX`.

**C. Communication.**
- `cloud_patch_req`: one aligned volatile word, written by the UI. The render reads it once a call and
  range-checks it; an unknown index is ignored.
- `cloud_r.notes`, `offs_forced`, `dropped`: volatile, written by the render only.
- Live CLOUD notes come through the existing SPSC ring, with the note masked and the velocity clamped.

**D. Numerical.**
- The pool's float output is added into the float mix. Denormals inside the pool were handled in 04-04.
- `off_left -= m` cannot underflow: every entry below m was emitted and dropped just before.

| Finding | Severity | Status |
|---|---|---|
| RT-06 [S3] `core/engine.c` pools_*: the first CLOUD cost figure was charged to KIT + SEQ, because the extra calls sat inside `npiq_render` and changed its register allocation. | S3 | **fixed**: the calls moved into `pools_*`, and their own code is counted as the CLOUD's. KIT + SEQ is 3 061.3 of 3 063 (D2). |
| RT-07 [S3] The whole instrument render at ×2 is over the ceiling in the model: 5 061.3 against 4 496. This is a budget finding, not an RT rule. | S3 | open, M0. Printed by `make cost` (AC-6) and shown at the checkpoint. |

Count: S1 0, S2 0, S3 2 (1 fixed, 1 open for M0). Black boxes: none. **Verdict: approved with S3.**

### Deviations (Task 1)

| # | Plan / audit said | Done | Why |
|---|---|---|---|
| D1 | `core/voice/cloud.*`, `fm.*`: behaviour fixed, NPIQ_HOT markers only | `fm.h` and `cloud.h`: the event struct became a typedef of `npiq_vev` (new `core/voice/vev.h`). The enum values now equal `NPIQ_VEV_*` (same values). | One shared routing needs one event type, with no cast or aliasing. Behaviour and layout are unchanged: fm hash aeb52a04, cloud hash 981c5389, every golden equal. |
| D2 | AC-6: KIT + SEQ "unchanged: 3 060.9 / 3 063" | **3 061.3** / 3 063 (+0.4). FM engine code 142.3 → **138.9**. | The engine struct grew and the render took three new calls; register allocation in `npiq_render` moved by a few instructions (two loops spill one more value). The CLOUD's own calls were moved out of `npiq_render` (`pools_*`, counted as CLOUD code). What is left is codegen noise, within the line. |
| D3 | Audit (AC-2): a CLOUD note that must wait "never blocks an FM or KIT note behind it"; 8 + 8 burst "each at most one call late" | Take order stays push order (docs/CORE.md, 03-05): a waiting note holds the notes pushed after it. Tested: all 16 sound, none lost, each TRACK in order; 3 calls interleaved, 5 grouped. The bound is 2 × ⌈8/3⌉ = 6. | The SPSC ring cannot skip an entry. Skipping would also change the recording order the stamps keep. The audit's wording contradicted the documented queue rule; the delay is bounded and tested instead. |
| D4 | AC-4: transport stop releases every CLOUD note (`npiq_cloud_all_off`) | Same as the FM (04-03 D2, accepted): stop gives the sequencer's notes their gate offs at sample 0, so they ring out with their release. Live notes sound on until their key-up. Panic uses `all_off`. | One routing for both TRACKS, and Carlos accepted that rule for the FM. A held key is not cut by the transport. |
| D5 | (none) | `tests/test_engine.c` `test_live_order`: its queue-bound part moved from TRACK 2 to TRACK 3, which is still silent. | TRACK 2 now takes at most 3 a call, and the test measures the 8-a-call take. |
| D6 | (none) | The routing counters moved: `fm_notes` → `fm_r.notes` (likewise `offs_forced`, `dropped`, `n_off`, `live_own`, `ev`, `nev`, `out`). Tests and app updated. | They are per-route state now. |

## Task 2: cost, RAM code, mutations, the app

### `make cost` (AC-6), rc 0

| Part, × 2, cycles/frame | Figure | Line |
|---|---|---|
| KIT + SEQ | **3 061.3** | 3 063 (D2) |
| FM pool | 846.8 | waiver 846.8 |
| the engine's FM code | **138.9** | `FM_GLUE_MAX` 142.3 |
| CLOUD pool (V = N = 2, events: 3 live + 5 sequencer + 4 pending) | **930.3** | waiver 948.0 |
| the engine's CLOUD code | **84.0** | `CLOUD_GLUE_MAX` 84.0, provisional (checkpoint) |
| of which a patch change (`npiq_cloud_prepare`, RT-02) | 11.1 | |
| **the whole instrument render** | **5 061.3** | 4 496 (113 %, over): printed, not a gate (RT-07) |

The CLOUD code figure is made of four parts:

| Part | Cycles a block |
|---|---|
| chunk path | 9 078 |
| call's start, with set_patch | 1 419 |
| live take | 160 |
| `pools_*` dispatchers | 40 |

### RAM code (AC-7; `make app-device`, built and **not installed**)

Placement switch: `NPIQ_CLOUD_RAM` in `app/npiq/units/core_unit.c`. The build is left at 0 (XIP) until the
checkpoint.

How the XIP build works:
- RAM code calls the pool through `NPIQ_CLOUD_FAR`: `cloud_begin` calls `npiq_cloud_all_off` and `set_patch`;
  `cloud_chunk` calls `npiq_cloud_render`.
- The pool calls the pitch core, which is RAM code, the same way: `npiq_pmod_init`, `_note`, `_hold`, `_set`,
  `npiq_pitch_inc`, `npiq_pitch_cents` and `npiq_tuning_get`.
- `fm1.toml ram_code_allow` vouches for `cloud_begin?` and `cloud_chunk?`.
- On the host and in `build/target`, `NPIQ_CLOUD_FAR` is a plain call. Every hash and cost figure is unchanged.

| Build | `.app_ram` | Against `NPIQ_RAM_RAMCODE` 32 768 | `NPIQ_RAM_FREE` |
|---|---|---|---|
| before (04-03 to 04-05) | 29 464 B, 89 functions | 3 304 left | 18 432 |
| **XIP** (`NPIQ_CLOUD_RAM` 0, committed) | **29 568 B**, 96 functions; ramcode ok | **fits, 3 200 left** | 18 432 (no line moves) |
| **HOT** (`NPIQ_CLOUD_RAM` 1) | **36 032 B**, 131 functions; ramcode ok | **over by 3 264** | 10 240 if the line goes to 40 960 |

- The engine's own growth in RAM code, measured in the XIP build, is **+104 B**.
- The CLOUD as RAM code adds a further 6 464 B.
- Both builds link and pass every check fm1-base runs (image 191 920 B and 192 248 B; SRAM free 358 172 B and
  351 708 B).

The first HOT build failed at the link with "relocation truncated to fit … cl_voice_init". The cause:
`npiq_cloud_init` was flash code making a direct call into RAM. It is now `NPIQ_HOT`, as `npiq_fm_init` is, and the
engine reaches it through `NPIQ_FAR` (a marker only).

`core_unit.c` also undefines `FLUSH` between kit.c and cloud.c. The device compiler had warned of a redefinition.

### Mutations (AC-8)

| Script | Result |
|---|---|
| `tests/mutate_engine_cloud.py` | **17 of 17 caught** |
| `tests/mutate_engine_fm.py` | **18 of 18 caught**. Patterns re-pointed to `route_*` in Task 1. |
| `tests/mutate_cloud.py` | **20 of 20 caught**. One pattern re-pointed to the `NPIQ_CLOUD_FAR` call; it was reported as SKIP, so 19 of 20, until fixed. |

What `mutate_engine_cloud.py` covers:
- gate length;
- off order (tie);
- live vel 0;
- ownership (key-down and key-up);
- the TRACK filter, both chunk and keys;
- merge order;
- the event bound;
- stop release;
- patch handover (unknown patch, set skipped);
- panic;
- mix add;
- the pending table;
- the live cap;
- the seed.

### The app (AC-3, AC-7)

- **Patch choice:** SEL + ALGORITHM with the focus on CLOUD cycles off, warm, glass, dark and breath.
  - The names are in `ui/strings.h` (`CLP_*`), with a compile check `cloud_patch_names_fit`.
  - New probes: `cloud_patch`, `cloud_notes`, `cloud_held`.
- **KEYS on TRACK 2** sound on the CLOUD pool. The key and key-up path is unchanged from 04-03.
- **New script `app/npiq/tests/cloud.txt`:** FM keys + CLOUD warm, 10 s recorded.
  - `check_app_sim.py audio`: the simulator equals `npiq_render --instrument --fm-patch 4 --cloud-patch 1` from
    block 14 on.
  - KEYS on CLOUD hold 1 and then 2 voices with the FM silent; key-ups release them; leaving KEYS releases them.
  - 0 refused, 0 lost.
- **Earlier scripts and checks are unchanged:** stage png, audio, fm audio, controls, steps, keys, time and time2.
  The 9 UI scenes are unchanged (`make test`). Default CLOUD patch OFF.
- **`make demo-app`** adds `build/demo-app/cloud_patches.wav` (`cloud_demo.txt`).
  - Each patch for 6 s: warm −12.2, glass −10.5, dark −12.8, breath −11.6 dBFS peak.
  - DRAG / JITTER section: −11.4 dBFS peak.
  - The 3-note chord on KEYS over the beat peaks at −2.9 dBFS. No clipping.

### Other gates

| Gate | Result |
|---|---|
| `make test` (gcc and clang) | rc 0. Goldens: d065e8d6, kit 8f882216, fm_beat 0e87274d, cloud_demo 03313963, **cloud_beat 4ce52326**, UI 9 scenes. Hashes: fm aeb52a04, cloud 981c5389. |
| `make sanitize` | rc 0 |
| `make target` | rc 0. Core symbols ok (16 objects). `sizeof(npiq_engine)` **19 976** of 24 576. |
| `make app-test` | rc 0 |
| `check_budget_doc` | 35 rows ok; self-test ok |

### `make emu-smoke` (rule of 04-05; a hint, not an acceptance criterion)

```
boot: first non-blank frame at 160 ms
screen at 1900 ms vs ref_demo.png: identical (0 of 57600 pixels differ)
screen at 11500 ms (playing): 7 colours, 210 pixels changed since 1900 ms
audio vs host_instrument.wav (44118 Hz, RMS -31.0 dBFS): correlation 1.0000 at lag 1965 samples (44.5 ms)
emu-smoke: pass (a hint, not an acceptance criterion)
```

The emulator ran the XIP build: `unshare -rn`, no `--usb`, `--remote` or `--fw`, nothing fetched. The demo beat
plays with the CLOUD OFF, and the device build's far calls run.

### Deviations (Task 2)

| # | Plan said | Done | Why |
|---|---|---|---|
| D7 | `core/voice/cloud.c`: NPIQ_HOT markers only | Also `NPIQ_CLOUD_FAR(...)` around the 7 calls into the pitch core, and `NPIQ_FAR` on `npiq_pmod_cfg_clamp` (UI side). `npiq_cloud_init` became `NPIQ_HOT`. | An XIP pool cannot call RAM code directly (±2 MiB reach). These are placement markers: plain calls on the host and in `build/target`, so the cloud hash and every cost figure are unchanged. |
| D8 | (none) | New `NPIQ_CLOUD_FAR` in `core/util/hot.h`, the `NPIQ_CLOUD_RAM` switch in `core_unit.c`, and `ram_code_allow` in `fm1.toml` | Both RAM code options build from the same tree, so the checkpoint picks one by flipping one define. |
| D9 | App script in "the app's tests" | `cloud.txt` added to `make app-test`; `cloud_demo.txt` added to `make demo-app` | Same pattern as fm.txt and fm_demo.txt |

Deferred (not this plan's code): `npiq_fm_patch_clamp` (UI, XIP) calls `npiq_pmod_cfg_clamp` (RAM) directly. It
links today, but it is the same reach hazard as SEQ_RAM 2. Proposed fix: `NPIQ_FAR` there too, in the next plan
that touches fm.c.

## Task 3: checkpoint decision (Carlos, 2026-12-19)

**xip**, and `CLOUD_GLUE_MAX` 84.0 approved.
- The CLOUD pool stays in XIP until M0 (`NPIQ_CLOUD_RAM` 0, the committed build): RAM code 29 568 B of 32 768.
- No line in `core/budget.h` moves; `NPIQ_RAM_FREE` stays 18 432.
- The whole render at × 2 (5 061.3 against 4 496) and the XIP cache's misses on the CLOUD are measured at M0; the
  pool moves to RAM code then if they matter (`NPIQ_CLOUD_RAM` 1, with the line raised).

Recorded in docs/BUDGETS.md ("The CLOUD in the render"), tools/cost/render_cost.py, core_unit.c, fm1.toml and
.paul/STATE.md.
