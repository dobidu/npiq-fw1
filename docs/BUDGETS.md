# CPU and RAM budgets

The numbers every phase must fit. **`core/budget.h` is the source.** This document explains the numbers,
and `make test` fails if a row below disagrees with the header (`tools/cost/check_budget_doc.py`).
Everything here is planned on the host; no number was measured on an FM-1.

## CPU

### The ceiling

| | Value | How |
|---|---|---|
| Clock | 360 MHz | stock (HANDOFF §3); 396 MHz is not used |
| Sample rate | 44 117.647 Hz | 24 MHz / 544 |
| Cycles per frame | `NPIQ_CYCLES_PER_FRAME` = 8 160 | 360 000 000 × 544 / 24 000 000 |
| Block | 256 frames = 5.80 ms = 2 088 960 cycles | fm1-base's render block |
| **Ceiling** | **60 % = 4 896 cycles per frame** (1 253 376 per block) | AC-09, decided by Carlos on 2026-12-12 |

| Macro | Value |
|---|---|
| `NPIQ_CPU_HZ` | 360000000 |
| `NPIQ_BLOCK_FRAMES` | 256 |
| `NPIQ_CYCLES_PER_FRAME` | 8160 |
| `NPIQ_CPU_CEILING_PCT` | 60 |
| `NPIQ_CYC_CEILING` | 4896 |
| `NPIQ_COST_UNCERTAINTY` | 2 |

**Why 60 %.** The render runs in the audio DMA interrupt. Everything else has to fit in the remaining 40 %
of each block: the screen (two bands per 33 ms UI cycle), keys, encoders, MIDI and USB, all in the main
loop. fm1-base's USB audio ring holds up only while the render stays under ~40 % of the block
(`bsp/chip/usb.c`). Above that, it needs **`FELUCCA_UAC_DEEP`**: a 1 024-frame ring (4 KB of RAM) and
+5.8 ms of latency on the USB audio stream. npiq turns it on (in 02-04's `fm1.toml`).

### CPU split

These are allocations, not measurements. Each phase builds its part, estimates it with `make cost`, and
measures it on the device after M0. When a part comes in over its line, it takes from the unallocated
cycles or the reserve, or its voice count goes down (HANDOFF §5.1: the voice counts are targets).

| Macro | Cycles/frame | Buys | Reasoning |
|---|---|---|---|
| `NPIQ_CYC_PLATFORM` | 400 | platform time inside the render window | DMA interrupt entry and exit, `uac_service` nested in the audio interrupt, MIDI. Unmeasured until M0 |
| `NPIQ_CYC_RESERVE` | 405 | general reserve (≥ 8.2 % of the ceiling) | worst cases: every voice starting in the same frame, parameter changes. 490 = 10 % of the ceiling (03-02); **03-05: − 63** to the KIT for live notes (Carlos, 2026-12-13): 427 = 8.7 %; **03-06: − 20** to the sequencer (Carlos, 2026-12-13): 407 = 8.3 %; **07-04: − 2** to the sequencer (Carlos, 2026-12-27): 405 = 8.27 %, the floor 8.2 % |
| `NPIQ_CYC_SEQ` | 248 | clock ≥ 1/384, sequencer, DRAG/JITTER/RICOCHET scheduling | runs once per block (`npiq_seq_block`), not per frame; 03-01 estimate 35, 03-02 with RICOCHET 109 (below); **03-06: + 20** (Carlos, 2026-12-13, from the reserve): 115.1 with the instruments' chance and JITTER and the merge's bounce write bounded at @34 (below); **07-04: + 8** (Carlos, 2026-12-27, 6 unallocated and 2 of the reserve): the start at a tick, `npiq_seq_restart_at`, 776 cycles in its block |
| `NPIQ_CYC_KIT` | 2703 | 8 mono instruments, their hits and their cuts | 03-02 estimate 1 180 with all 8 voices on, every path counted (below); was 880 (~110 a voice), a guess about 3 times low. **03-03: + 180** (Carlos, 2026-12-13): the hits (`npiq_kit_hit`, 40 a block at most), the per-voice cuts and the engine's sorting were not in the 03-02 line; after the per-voice render the whole instrument path is 1 484 a frame (below). **03-05: + 63** (Carlos, 2026-12-13, from the reserve): live notes, up to 8 a block (one a voice), each a hit at offset 0; the instrument path with them is 1 521.3 a frame (below) |
| `NPIQ_CYC_FM` | 230 | voices × operators set in phase 4 | cut from 800 in 03-02 to fit the KIT, and by 90 in 03-03 (to the KIT). At the KIT's rate (~150 a voice), 230 at × 2 buys less than one voice: phase 4 decides voices and operators against it, or the M0 calibration frees cycles |
| `NPIQ_CYC_CLOUD` | 170 | voices set in phase 4 | cut from 520 in 03-02, and by 90 in 03-03 (to the KIT). 3 detuned oscillators, one filter, DRIFT a voice; the voice count follows (4 is no longer affordable at × 2) |
| `NPIQ_CYC_TAPE` | 100 | 1 mono track | recording at Fs/2, varispeed playback with interpolation (03-02: 120 → 100) |
| `NPIQ_CYC_MIX` | 60 | 4 TRACK gains, pan, sends | 03-02: 80 → 60 |
| `NPIQ_CYC_PUMP` | 30 | ducking from a key TRACK | one envelope follower, one gain (03-02: 40 → 30) |
| `NPIQ_CYC_WEAR` | 230 | the master chain, stereo | saturation, rate, bits, wow/flutter, noise, compressor (03-02: 400 → 230; fewer stages, or some at Fs/2) |
| `NPIQ_CYC_ECHO` | 120 | tape echo, mono line | modulated read with interpolation, loop filter, saturation (03-02: 180 → 120) |
| `NPIQ_CYC_REVERB` | 140 | small FDN or Schroeder, on a send | 4 lines at Fs/2 (03-02: 250 → 140) |
| `NPIQ_CYC_LIMITER` | 60 | output limiter | stereo, look-ahead free (03-02: 80 → 60) |
| `NPIQ_CYC_ALLOCATED` | 4896 | | sum |
| `NPIQ_CYC_UNALLOCATED` | 0 | | ceiling − sum: the first place a part over its line takes from (07-04: its 6 to the sequencer) |

The per-part costs assume single-precision float on the FPU, code in RAM (`PLAT_RAM_CODE`), and no
libm (polynomials instead: docs/CORE.md). They are design guesses. The ×2 rule below keeps them honest.

**The 03-02 rebalance (2026-12-12, Carlos).** The KIT's first estimate, 1 229 cycles a frame (× 2 = 2 459; 1 180 after
the crossfade got its own loop),
came in 2.8 times over its 880, and the sequencer with RICOCHET at 109 (× 2 = 218) over its 120. The
880 assumed ~110 a voice; a voice with two polynomial sines, a filter and its envelopes costs 95–170 in the
model. Making the voices fit 880 would have meant redesigning them, so the lines moved instead: the KIT to
2 460, the sequencer to 220. The 526 unallocated cycles, 10 from the reserve (now exactly 10 %) and cuts
to the later parts (FM 800 → 320, CLOUD 520 → 260, WEAR 400 → 230, REVERB 250 → 140, ECHO 180 → 120,
and 20 or less from TAPE, MIX, PUMP and LIMITER) pay for it. The frame is now fully allocated.

What follows from it: the later lines are now tight, and the same ×3 surprise in FM or CLOUD would not
fit. Their voice counts are targets (HANDOFF §5.1) and go down first. The calibration at M0 is the other
lever: the model counts both sides of every `if` and treats the estimate × 2, so if the device runs at, say,
half the model, the factor and these lines are redone with the measured numbers.

### Estimating cost on the host: `make cost`

See "Static estimate" below. Until the device can be measured, a part is within its line only if its
estimate **× `NPIQ_COST_UNCERTAINTY` (2)** fits.

## RAM

The FM-1 has 512 KiB of SRAM and no external RAM. fm1-base offers two layouts (`fm1.toml ram_layout`):

| Layout | Areas |
|---|---|
| `fixed` (default, `device/app.ld`) | RAM code 32 KiB, `.data`/`.bss` 96 KiB, pool 336 KiB, each checked on its own |
| `packed` (`device/app_packed.ld`) | RAM code + `.data`/`.bss` + pool in one 464 KiB budget, 8 KiB spare kept by the build; the stacks sit above it |

### The table (packed)

| Macro | Bytes | Area | Source |
|---|---|---|---|
| `NPIQ_RAM_PLATFORM_DATA` | 27648 | .data/.bss | fm1-base README: template `--no-ble`, 27 KB RAM (October 2026), with `companion = true` as npiq will have it |
| `NPIQ_RAM_PLATFORM_POOL` | 512 | pool | the template's 68 KB pool, less its 240 × 144 canvas (67.5 KiB, `device/gfx.c` `cv_px` in `.pool`) |
| `NPIQ_RAM_UAC_DEEP` | 4096 | .bss | `FELUCCA_UAC_DEEP`'s 1 024-frame ring (`bsp/chip/usb.c`); counted in full on top of the template, whose own (shallower) ring is already in its 27 KB: errs high |
| `NPIQ_RAM_USB_ROUTE` | 2048 | pool | `APP_USB_ROUTE`'s block, `uac_in[2 × 256]` (fm1-base `device/main_fm1.c`): the computer's audio as the TAPE's source (plan 07-04) |
| `NPIQ_RAM_RAMCODE` | 46080 | RAM code | the audio path as `PLAT_RAM_CODE`, out of the XIP cache's way (plat.h). The build reports it. 24 576 until 04-03; + 8 192 for the FM TRACK (Carlos, 2026-12-18); + 4 096 for the mix bus and the limiter (Carlos, 2026-12-20); + 4 096 for WEAR (Carlos, 2026-12-20); + 4 096 for the FX (Carlos, 2026-12-21); + 512 for the phase 5 close (Carlos, 2026-12-23); + 512 for the SCENES' mute and cents (Carlos, 2026-12-26, plan 07-01) |
| `NPIQ_RAM_ENGINE_MAX` | 24576 | .bss | `npiq_engine`: voices, sequencer, effects' state (not their delay lines). 03-03: 12 392 B on the target (two patterns, sequencer, KIT, events, mix); a test fails above this |
| `NPIQ_RAM_PROJECT` | 12288 | .bss | the working project (format estimate in docs/FLASH-MAP.md) |
| `NPIQ_RAM_CANVAS` | 23040 | pool | `APP_CANVAS_PX` = 240 × 48 RGB565 (≤ 24 KiB, HANDOFF §4.8; a band is drawn in strips) |
| `NPIQ_RAM_TAPE` | 253952 | pool | 248 KiB: mono, 16-bit, Fs/2 (22 059 Hz) = **5.76 s** (≥ 4 s, HANDOFF §5.1); 256 KiB (5.94 s) until 07-04, decision 7 |
| `NPIQ_RAM_ECHO` | 45056 | pool | 44 KiB: mono, 16-bit, Fs/2 = 1.02 s of echo |
| `NPIQ_RAM_REVERB` | 16384 | pool | small FDN lines, 16-bit, Fs/2 |
| `NPIQ_RAM_PACKED_SPARE` | 8192 | | kept by the build |
| `NPIQ_RAM_USED` | 463872 | | sum |
| `NPIQ_RAM_PACKED_TOTAL` | 475136 | | 464 KiB |
| `NPIQ_RAM_FREE` | 11264 | | 11 KiB left (26 KiB before the RAM code line grew in 04-03, 18 KiB before 05-01, 14 KiB before 05-02, 10 KiB before 05-03, 6 KiB before 05-07, 5.5 KiB before 07-01, 5 KiB before 07-04's TAPE at 248 KiB less the USB route) |

Stacks, outside the 464 KiB (fm1-base defaults; `stack_check` checks them at build time):

| Stack | Bytes | Note |
|---|---|---|
| main loop (`main_stack`) | 24320 | the UI and USB run here |
| interrupts (`irq_stack`) | 7936 | **the render runs here**; core/ uses no recursion and no VLAs (docs/CORE.md) |

### Layout chosen: `packed`

The fixed layout doesn't fit at a 256 KiB TAPE:

| | Pool needs | Pool has |
|---|---|---|
| fixed, TAPE 256 KiB | 355 328 B | 344 064 B: **11 264 B short** |
| fixed, TAPE that fits | 250 880 B of TAPE (245 KiB, 5.69 s) | |

The fixed layout also strands what npiq doesn't use: ~8 KiB of the 32 KiB RAM-code region and ~29 KiB of
`.data`/`.bss` (68 608 B used of 98 304). Packed puts all of it in one budget. That keeps TAPE at the
HANDOFF's 256 KiB and leaves 26 KiB free. So npiq's `fm1.toml` (02-04) sets `ram_layout = "packed"`. If
packed ever had to go, TAPE drops to 245 KiB (5.69 s) and everything else stays.

The template's measured RAM is a `--no-ble` build. npiq has no Bluetooth or WiFi (HANDOFF §6), so none
of the radio rows of the fm1-base table apply.

## Static estimate

`make cost` links core/'s target objects into one ELF (`build/target/cost.elf`), so every call names its
target. It then runs `tools/cost/target_cost.py` over the JieLi `objdump -d -mcpu=r3` output:

- **The per-frame body** is the instructions of `npiq_render`'s one loop (from its backward branch's target
  to the branch). Each call in it adds the callee's whole cost, recursively, tail calls included.
- **A callee's cost** is the sum of all its instructions, both sides of every `if` counted, so it is an upper
  bound on any one path. A callee whose flow has no cycle costs its **costliest path** instead (03-03): a
  conditional block (`if (c) {`) counts whole, every call on the path adds its callee.
- **Composed estimates** (03-03, `tools/cost/render_cost.py`): a callee may be given a fixed cost a call, from
  its own per-block run, and a call site a bound per block (a flow fact, as `@N` for loops).
- **It stops rather than guesses** on: an indirect call or jump, a call to a symbol it cannot see, a loop in
  a callee without `--trips FUNC=N`, or an entry function without exactly one loop.
- **The cost table:** 1 cycle an instruction; branch, call and return 2; push and pop 1 per register;
  divide and float divide 16; 32×32→64 multiply 2. Every entry is marked unmeasured. Paired issue
  (`#` in the listing) is ignored, so the count errs high.
- **Not modelled:** the pipeline, the caches, XIP misses (code in flash). The audio path is meant to run from
  RAM (`PLAT_RAM_CODE`, 02-04) so that XIP misses don't apply. Stalls on data are not modelled either.
- **The report records** the objdump binary's sha256, the ELF's and each object's, so a number can be
  reproduced.

### Result for the 02-01 probe (2026-12-12; 03-03: per block)

Since 03-03 `npiq_render` has instrument-mode loops too, so the probe is estimated per block with its loop at 256
and the others at 0: **203 cycles a frame, × 2 = 8.4 %** of the ceiling (the instrument's set-up code counted
once). The 02-01 table:

| Function | Instructions | Cycles (model) |
|---|---|---|
| `npiq_render` loop body | 14 | 18 |
| `npiq_probe_tick` | 91 | 116 |
| `npiq_out_sample` × 2 (L, R) | 26 each | 36 each |
| **Per frame** | | **206 = 4.2 % of 4 896; × 2 = 412 = 8.4 %** |

By class: ALU 74, branch 46, float 32, return 22, store 12, load 7, push 7, call 6. The three calls a
frame (RT-02 in 02-01) cost 6 + 22 + 7 = 35 cycles of call, return and push: about 17 % of the probe. Real
TRACKS do much more work per call, so this matters less as the engine grows. If it does, inline them
(`static inline` in their headers).

### Result for the sequencer (03-01, 2026-12-12)

`npiq_seq_block` runs once per block, so the frame model doesn't fit it. `make cost` runs the tool a second
time with `--per-block npiq_seq_block --block 256`:
- **Loops.** The tool finds the function's loops (backward branches, one per header). The Makefile gives a
  bound for each, in header order; a different number of loops stops the run.
- **Per-entry bounds.** A plain bound N limits the body to N runs each time the loop is entered.
- **Total bounds.** `@N` limits the body to N runs in the whole block: a flow fact.
- **Cost.** Each instruction costs its cycles times the bounds around it. The total is divided by 256.

The worst case is 300 BPM, every TRACK at 1/32, every step on, all 8 KIT instruments on every step, and every
step carrying 16 locks. A 1/32 step is then 1 102 samples, more than a 256-frame block. So at most one step per
TRACK becomes due in a block, and the scheduler's step loop runs twice: that step, then the check that stops.

| Loop (header order) | Bound | Why |
|---|---|---|
| chunk | 1 | a 256-frame block is one chunk (`NPIQ_SEQ_CHUNK` 1 024) |
| TRACKS | 4 | |
| steps | 2 | one step due a block, plus the stopping check |
| locks | @64 | 4 steps played × 16 locks |
| instruments | @11 | 8 on the KIT, 1 on each other TRACK |
| insertion | @39 | a KIT step's 8 events shift past at most each other (0 + 1 + … + 7 = 28), plus 11 exits. With the total offset within half a step, an event never precedes an earlier step's event at a steady tempo |
| merge | 12 | 11 events out, plus the exit |
| `npiq_clock_advance` (`--trips`) | 13 | at most 12 ticks in 256 samples at 300 BPM, plus the exit |

| | Cycles (model) |
|---|---|
| `npiq_seq_block`, whole, loops bounded | 8 008 |
| `npiq_clock_advance` × 13 | 936 |
| `npiq_clock_set_bpm` | 12 |
| **Per block** | **8 956 = 35.0 a frame; × 2 = 70 = 58 % of `NPIQ_CYC_SEQ`** |

Divides take 1 648 of the cycles: grid sample, half step, DRAG and lock in samples, JITTER range. A tempo jump
can bunch steps for one block. That is a one-block event, inside the reserve.

**With RICOCHET (03-02).** Every voice may have a ball in flight. A gap is at least 88 samples, so a ball
bounces at most 3 times in a 256-frame block: 11 × 3 = 33 bounces. The merge then has 12 more loops' worth
of work, and the optimiser splits it into these loops (header order, after the first six above):

| Loop | Bound | Why |
|---|---|---|
| merge | @45 | 11 step events + 33 bounces + the exit |
| merge, through a queue event | @12 | 11 + the exit |
| merge, through a bounce | @34 | 33 + the exit |
| ball scan | @495 | 45 merge rounds × 11 voices |
| gaps thrown | @176 | 11 hits × 16 gaps |
| gaps reversed (inverted) | @88 | 11 hits × 8 swaps |

| | Cycles (model) |
|---|---|
| `npiq_seq_block`, whole, loops bounded | 26 966 |
| `npiq_clock_advance` × 13, `npiq_clock_set_bpm` | 948 |
| **Per block** | **27 914 = 109.0 a frame; × 2 = 218 = 99 % of `NPIQ_CYC_SEQ` (220)** |

**Per-instrument chance and JITTER (03-06).** Each KIT instrument (and each other TRACK) has its own chance, a hash with
its own salt drawn only when the chance is under 100 (`inst_plays`), and its JITTER adds to the TRACK's. The KIT
instruments' loop grows from 183 to 216 instructions. The optimiser lays the merge out again in three loops (header
order); the old layout put the bounce's write to `out[]` (about 25 instructions, once a bounce) in the loop bounded
@12, an undercount of about 2.6 a frame at × 2 that 03-06 corrects:

| Loop | Bound | Why |
|---|---|---|
| merge, entry and bounce write | @34 | the chunk's entry + 33 bounces |
| merge, through a queue event | @12 | 11 + the exit; its first two instructions (the `best == TRACKS` exit test) run every round, up to 45: 33 × 3 cycles more, 0.8 a frame at × 2, inside the margin below |
| merge, every round (bounce emit, head scan) | @45 | 11 step events + 33 bounces + the exit |
| ball scan | @495 | 45 merge rounds × 11 voices |

| | Cycles (model) |
|---|---|
| **Per block** | **29 476 = 115.1 a frame; × 2 = 230.3 = 96 % of `NPIQ_CYC_SEQ` (240)** |

Over the 220 line (and the render's 3 043, at 3 058.9), Carlos moved 20 from the reserve (427 → 407, 8.3 %) to the
sequencer (2026-12-13). The render's lines become 3 063: 3 058.9 + 0.8 fits.

Divides: 2 224 cycles (the first gap and restitution once per hit; none per bounce).

**The gap rule shared (03-07).** `ball_hit`'s gap loop moved into two inline helpers that `npiq_rico_gaps` (the
UI's figure) also calls. The optimiser's merge layout is sensitive to how they are written: a helper taking the
settings by pointer, or `rico_keep16` clamping again, moved `ball_hit` out of the `@12` loop into the `@34` one, a
model at 257–260 a frame, × 2 (an overcount: only a step's hit calls `ball_hit`). Written with values, the decay
clamped once, the layout is the 03-06 one: the same twelve loops, the same nesting (`@12` 381 instructions ⊃ `@45`
121 ⊃ `@495` 13), so `SEQ_LOOP_TRIPS` keeps its meaning unchanged. The gap loop is 3 instructions shorter:

| | Cycles (model) |
|---|---|
| **Per block** | **28 932 = 113.0 a frame; × 2 = 226.0 = 94 % of `NPIQ_CYC_SEQ` (240)** |

The engine's `rico_k` (one byte store an event, 11 at a start) brings the render to 3 060.5 of 3 063.

### Result for the KIT (03-02, 2026-12-12)

`npiq_kit_render_add` runs once per block, so `make cost` estimates it with `--per-block --block 256`. The worst
case is all 8 voices on for the whole block, each starting with its 32-frame crossfade. The render takes the
block in chunks of at most 256 frames; each voice renders its chunk in two loops, the crossfade (at most
`FADE_N` = 32 frames: triggers fall between calls) and the rest.

| Loop | Bound |
|---|---|
| chunk | 1 |
| per voice: crossfade, rest | 32, 256 (× 8 voices) |

| | Cycles (model) |
|---|---|
| **Per block** | **302 133 = 1 180 a frame; × 2 = 2 360 = 96 % of `NPIQ_CYC_KIT` (2 460)** |

95–175 instructions a voice a frame; float is a third of them. Each kind of voice is its own inlined function
(no `switch`, so no jump table the tool cannot follow), and its changing state lives in a local copy so it stays
in registers. `npiq_kit_trigger` runs per hit, not per frame, and was not estimated in 03-02: its instrument `switch`
compiles to a `tbh` jump table that the tool does not follow.

RAM: `npiq_kit` is 928 B, `npiq_seq` 5 812 B on the target: 6 740 B of `NPIQ_RAM_ENGINE_MAX` (24 576).
Code: `kit.o` 11.1 KB and `seq.o` 3.6 KB of `.text`, against `NPIQ_RAM_RAMCODE` (24 576) once the audio path is
RAM code.

### The render, instrument mode (03-03, 2026-12-13)

The engine renders the KIT one voice at a time, in instrument order, each voice cut only at its own hits (the
open hat also at the closed hat's chokes); each voice is its own out-of-line function (`npiq_kit_kick` …). `make
cost` runs `tools/cost/render_cost.py`, which composes one 256-frame block:

| Part | How | Cycles (model) |
|---|---|---|
| S `npiq_seq_block` | its own per-block estimate (above) | 28 012 |
| K each voice | its function for one block: crossfade 32, rest 256 | 23 853 (click) … 48 114 (snare); **302 259 for the 8 = the KIT line, 1 181 a frame** |
| A each voice | the same with no frames: one call | 107 … 114 |
| O `npiq_out_block` | 512 samples, its one loop | 17 451 |
| `npiq_kit_hit` | costliest path (the instrument chosen by an `if` chain) | 448 a call |
| R `npiq_render` | its loops in order: probe 0, chunk 1, KIT events counted @55, starts 9, sorted @55, then each voice's run @5 (the open hat @10: + the closed hat's chokes); S, O and each A fixed a call | 78 456 |
| **One block** | **R + Σ (K − A)**: each call pays A, a voice's calls add up to one block of frames | **379 832 = 1 484 a frame** |

× 2 = **2 967 a frame = 100 %** of `NPIQ_CYC_SEQ + NPIQ_CYC_KIT + NPIQ_CYC_MIX + NPIQ_CYC_LIMITER` (2 980). The
KIT's render alone: × 2 = 2 361 = 89 % of `NPIQ_CYC_KIT`.

How it got there (Carlos's choice at the 03-03 checkpoint: make it cheaper first, then move the rest):

| Step | Cycles a frame | × 2, of the lines |
|---|---|---|
| first composed estimate (the KIT cut at every event, trigger summed over all its branches) | 1 731 | 124 % of 2 800 |
| the cut only at KIT events; the output stage one call a chunk; the trigger's costliest path | 1 544 | 110 % |
| each voice cut only at its own hits, its own function (no chunk loop: the engine passes ≤ 256) | 1 484 | 106 % |
| `NPIQ_CYC_KIT` + 180 from FM (− 90) and CLOUD (− 90): the hits, cuts and sorting were not in the 03-02 line | 1 484 | **100 % of 2 980** |

Bounds: an event loop of at most 55 a block, 40 of them on the KIT, at most 5 on one voice (2 steps and 3 bounces
of its ball; `NPIQ_ENGINE_VOICE_EV_MAX`, asserted in the worst-case test, which reaches 3). The choke's call is
compiled into every voice's run, so it counts 8 × 5 where 5 is the most: about 600 cycles a block over. A shared
function per kind of voice was tried and dropped: its loops came out 6–8 % longer (one more spill), which ate the
saving.

**Live notes (03-05, 2026-12-13).** `take_notes` takes at most 8 notes a call (`NPIQ_NOTE_PER_CALL`), one a KIT voice;
each KIT note is a hit at offset 0 of the first chunk. The render's loops in order: probe 0, take_notes 8, chunk 1,
events @63, starts 9, sorted @63, each voice's run @6 (the open hat @12). R becomes 88 078; one block **389 454 = 1 521.3
a frame, × 2 = 3 042.6**, over the 2 980 by 62.6. One note a call (the closed hat, the costliest: it also chokes the
open hat) was already over (2 981.7): each live hit costs about 9.5 a frame at × 2. Carlos's choice: 8 a call (a chord
plays together, as played), the KIT line + 63 from the reserve (490 → 427, 8.7 % of the ceiling): the lines are now
2 980 + 63 = 3 043, and 3 042.6 fits them (the × 2 is on the estimate, not on the lines; a first proposal of + 32
halved it wrongly and was corrected before it was applied).

RAM (03-03, target): `sizeof(npiq_engine)` **12 392 B** of `NPIQ_RAM_ENGINE_MAX` (24 576). The app's RAM code
(`tools/ramcode.py`): **17 304 B** in 26 functions (`.ram_text` 20 712 B with the platform's) of
`NPIQ_RAM_RAMCODE` (24 576).

### The pitch core, per voice (04-01, 2026-12-14)

The FM and CLOUD voice counts are not set yet; they will come from measured cost per voice (Carlos, 2026-12-13).
This is one of the inputs. No line was moved.

`npiq_pmod_run_inc` (DRIFT, glide and vibrato all on) for one 256-frame block:
- loops: the tick loop @9 (256 / 32, plus one if the block starts mid-tick) and the samples @256
  (`PITCH_LOOP_TRIPS`);
- cost: 4 611 cycles = **18.0 cycles/frame, 36.0 at ×2**, which is 16 % of `NPIQ_CYC_FM`.
`make cost` prints it after the render.

A pitched voice pays this on top of its oscillators. At ×2 it is already 16 % of FM's 230, so the FM plan must
choose between three options:
- set the modulation once per voice;
- share DRIFT across a voice's operators (one `npiq_pmod` a voice, not one per operator);
- ask for cycles.

RAM:
- `npiq_pmod` is 100 B a voice (host and target);
- the user tunings (`npiq_tuning_bank`) take 192 B;
- the factory tunings take 192 B of rodata.

`npiq_pmod_set` costs about 250 cycles (divides and a square root). It runs when settings change, not every block,
and the engine plan counts it if the render calls it.

### The FM voice (04-02 Task 3, 2026-12-14)

`make cost` prints `tools/cost/fm_cost.py`'s model into `build/target/cost_fm.txt`, with the event bound
`FM_EVENTS` = `NPIQ_FM_EV_MAX` = 12.
- Each loop of the voice is its own out-of-line function, measured on the target compiler's output.
- The pool's cost is composed: P(V, E) = render + E·event + (E + 1)·run_all + V·(voice + E·segment).

| part | cycles |
|---|---|
| worst algorithm (7) | 102 a call + 96 a sample |
| pitch modulation, one tick | 587 |
| envelope tick | 414 |
| one more segment a voice (an event's cut) | 1 633 |
| a note (band cap included) | 2 238 |
| an event (apply + the costliest handler) | 3 422 |

| V | no events | ×2 | 12 events | ×2 |
|---|---|---|---|---|
| 1 | 151.6 | 303.3 | 390.5 | 780.9 |
| 2 | 301.7 | 603.4 | 617.5 | 1 235.1 |
| 3 | 451.8 | 903.5 | 844.6 | 1 689.2 |
| 4 | 601.8 | 1 203.7 | 1 071.7 | 2 143.4 |
| 5 | 751.9 | 1 503.8 | 1 298.8 | 2 597.6 |
| 6 | 902.0 | 1 803.9 | 1 525.9 | 3 051.7 |

At Task 3 **no voice count fitted `NPIQ_CYC_FM` = 230 at ×2**: one voice with no events needed 303.

Sizes then: `npiq_fm_voice` 452 B, `npiq_fm` 3 280 B (static bound 4 096), `fm.o` .text 10 182 B, sine table 4 100 B
rodata.

### The FM voice after the cost round (04-02 Task 4, 2026-12-18)

Carlos chose to make the voice cheaper first. Four changes:
- the pitch modulation runs once a tick (`npiq_pmod_hold`);
- the operators render one at a time;
- the velocity gain comes from a table;
- the mono stack search and shift run one after the other, and an event's crossfade is counted once, on its voice.

Part of the drop is the model's bound getting tighter, not work removed: the envelope stages and the algorithm
dispatch are bit tests, not jump tables, which the model counts whole. That part is 946.1 → 846.8 for 2 voices with
12 events. The split is in 04-02-EVIDENCE.md.

The model is now P(V, E) = render + E·(event + crossfade + one cut) + (E + 1)·run_all + V·(voice + E·cut). Ticks
are counted once a tick, not once a segment.

| part | before | after |
|---|---|---|
| worst algorithm, a sample | 96 + 6 (out_add) | 82 (alg 5) |
| pitch modulation | 587 a segment | 220 a tick + 33 a segment |
| envelope tick | 414 | 344 |
| one more segment a voice (an event's cut) | 1 633 | 462 |
| a note (band cap included) | 2 238 | 1 065 |
| an event, all included | 3 422 | 2 909 |

| V | no events | ×2 | 12 events | ×2 |
|---|---|---|---|---|
| 1 | 121.5 | 243.0 | 281.4 | 562.8 |
| 2 | 241.4 | 482.8 | 423.4 | 846.8 |
| 3 | 361.3 | 722.6 | 565.5 | 1 130.9 |
| 4 | 481.2 | 962.5 | 707.5 | 1 415.0 |
| 5 | 601.2 | 1 202.3 | 849.5 | 1 699.1 |
| 6 | 721.1 | 1 442.1 | 991.6 | 1 983.2 |

**Still no voice count fits 230 at ×2.** One voice with no events needs 243.

The stop rule was 2 voices with 12 events at ≤ 570. It is not met (846.8), so the round ended there.

A correction: the "KIT slack, about 340" listed above is the KIT's render alone (2 361 of 2 703). The KIT line
also pays the hits, cuts and live notes. The whole instrument path is at 3 060.5 of 3 063, so the KIT line has no
slack to give.

Remaining sources:
- the reserve (407, at its tested floor of 8.3 %);
- CLOUD (170, not designed yet);
- the lines of TRACKs and effects not built yet;
- the ×2 calibration at M0;
- a lower event bound.

This is the 04-02 checkpoint's decision. No line moves without Carlos.

Sizes: `npiq_fm_voice` 436 B, `npiq_fm` 3 312 B (static bound 4 096), `fm.o` .text 7 300 B; rodata: sine table
4 100 B, velocity table 512 B.

### FM in the render (04-03, 2026-12-18)

The engine plays the FM TRACK (docs/CORE.md, "FM TRACK"). Its code in `core/engine.c` is out of line, one loop a
function, so `make cost` (`tools/cost/render_cost.py`) costs every part on its own. All bounds come from the
engine's headers.

**The KIT + SEQ path.** In R, the FM calls are fixed at 0. Only their call sites and the live-note branch stay in
`take_notes`. R goes from 90 362 to 90 423. One block is 391 799 cycles = 1 530.5 a frame, and **× 2 = 3 060.9 of
3 063** (it was 3 060.5). The FM's live branch first sat inline in `take_notes`, counted 8 times a call: that put
the path at 3 063.9, so it moved out of line (`fm_live`).

**The FM part, one 256-frame block (cycles):**

| part | how | cycles |
|---|---|---|
| `off_find`, `off_drop` | 4 pending gates; a shift of at most 3 | 38, 61 a call |
| `fm_offs_until` | 5 rounds, 4 scans each | 698 a call |
| `fm_seq_note` | costliest path | 935 a call |
| `fm_chunk` | live notes 3, event scan 63 (5 of them FM), gates 4, the mix 256 | 9 512 a chunk |
| `npiq_fm_prepare` | 4 operators, the band table (17 steps × the graph) | 7 869 |
| `fm_begin` | costliest path: a patch change (`npiq_fm_set_patch`: prepare + 2 voices) | 8 530 |
| `fm_live` | 4 a call (the 4th finds the 3 taken) | 168 |
| the pool, V = 2, 12 events | `tools/cost/fm_cost.py` | 108 395 |

At × 2:
- the pool is **846.8** a frame, the 04-02 waiver figure (`FM_POOL_WAIVER`);
- the engine's FM code is **142.3** (`FM_GLUE_MAX`), of which 66.6 is a patch change in that block;
- together **989.1 = 430 % of the FM line (230)**: over the line, decided at M0 (Carlos, 2026-12-18).

`make cost` fails if either figure grows. `FM_GLUE_MAX` is the measured figure, provisional until the 04-03
checkpoint.

A patch change costs a whole `npiq_fm_prepare` in the render. The engine takes at most one a call, so 66.6 is
counted in every block's worst case.

**RAM code (`make app-device`, built and not installed).** The FM's audio path is now `PLAT_RAM_CODE` (NPIQ_HOT):
- markers only in `fm.c`, `pmod.c` and `tuning.c`; the fm hash stays aeb52a04;
- the pool's set-up chain moved too (`npiq_fm_init`, the voice's and the pitch's init), because it shares the
  audio path's helpers;
- the engine's set-up calls into it once through `NPIQ_FAR` (fm1-base `PLAT_FAR`): RAM and XIP sit farther apart
  than a direct call reaches.

| | before (03-07) | with the FM |
|---|---|---|
| the app's RAM code (`.app_ram`) | about 18.4 KiB | **29 464 B in 89 functions** |
| against the RAM code line (24 576) | fits | **over by 4 888 B** |
| against the line as moved (32 768) | | **fits, 3 304 B left** |
| the FM's share | | about 10.5 KB (`npiq_fm_prepare` 1 918, `npiq_pmod_note` 564, `fm_chunk` 474 …) |

The packed layout still has room: 114 484 B of 475 136 used, 360 652 free.

**Decision (Carlos, 2026-12-18, the 04-03 checkpoint):** `NPIQ_RAM_RAMCODE` 24 576 → **32 768**, taken from the free
packed RAM (`NPIQ_RAM_FREE` 26 624 → 18 432). The FM stays out of the XIP cache's way. `FM_GLUE_MAX` 142.3 is
accepted as the engine's FM figure.

`sizeof(npiq_engine)` on the target is **17 600 B** of 24 576: the pool is 3 312 B and its chunk buffer 1 024 B.

### The CLOUD voice (04-04, 2026-12-19)

The CLOUD voice and pool ([CLOUD.md](CLOUD.md)) are costed by `tools/cost/cloud_cost.py`, part of `make cost`. Every
loop is in an out-of-line function,
bounded by the voice's constants (`core/voice/cloud.h`, `core/pitch/pmod.h`). The KIT + SEQ path (3 060.9) and the
FM part (989.1) are unchanged.

The tables below are the measurement before the checkpoint (both methods, V and N up to 4); the decision and the
figures after it follow ("Decision").

**The parts (cycles, on the target build):**

| part | cost |
|---|---|
| table saw kernel | 39 a call + 19–21 a sample |
| table pulse kernel | 56 + 42–44 a sample |
| PolyBLEP saw kernel | 36 + 28–30 a sample |
| PolyBLEP pulse kernel | 42 + 54–56 a sample |
| the filter (`npiq_cloud_svf_run`) | 63 + 20 a sample |
| a tick: envelopes 108, filter coefficients 208, pitch modulation 220 | 536 |
| a tick: DRIFT walks, oscillator steps | 105 + 50 (N − 1), 154 + 99 (N − 1) |
| a crossfade's extra | 638 (882 before the cost round) |
| an event (V = 4, a steal: pick, note, crossfade set-up) | 2 422 + 183 (N − 1) |

**The worst case** (defined in the plan before measuring): V voices sounding at N oscillators, pulse, DRIFT on every
oscillator, a filter update every tick, 12 events in the block, each a steal. Cycles a frame at × 2, against
`NPIQ_CYC_CLOUD` = 170:

| | N = 1 | N = 2 | N = 3 | N = 4 |
|---|---|---|---|---|
| table, V = 1 | 456.6 | 586.7 | 716.8 | 846.8 |
| table, V = 2 | 705.0 | **948.0** | 1 191.0 | 1 433.9 |
| table, V = 4 | 1 201.7 | 1 670.5 | 2 139.4 | 2 608.2 |
| PolyBLEP, V = 2 | 746.9 | 1 031.7 | 1 316.6 | 1 601.4 |

With no events the table pool costs 208.1 (V = 1, N = 1) up to 2 090.8 (V = 4, N = 4). One voice, one saw, no
events: **160.0**, the only case under 170.

**Nothing with V ≥ 2 and N ≥ 2 fits 170.** That is the plan's stop rule: the checkpoint gets the numbers.

**The cost round (one, inside Task 2).** The crossfade's state moved into locals with one bound a call, bit for
bit (the cloud hash and golden unchanged): a crossfade 882 → 638, V = 2, N = 2 at the worst case 974.7 → 948.0. The
kernels were already lean (the table saw is 19 instructions a sample, the filter 20), so the rest is the work
itself.

**Where the cycles are** (V = 2, N = 2, table pulse, worst case, per frame at × 2): the 4 oscillators about 344
(43 a sample each), the 2 filters 80, the ticks about 118, the render's own code about 84, the 12 steals 322.4
(948.0 − 625.6, the same pool without events). The oscillators dominate; a saw instead of a pulse halves them.

**RAM code.** The render, `npiq_cloud_set_patch` and `npiq_cloud_all_off` reach 36 of cloud.c's functions:
**6 282 B of .text** with both methods' kernels (the 8 shared pitch functions, 1 326 B, are already RAM code for
the FM). That is against the **3 304 B** left under `NPIQ_RAM_RAMCODE`. The app is not changed in this plan
(`make app-device` stays at 29 464 B).

**RAM.** `sizeof(npiq_cloud)` at V = 4, N = 4 is 2 288 B on the target, within the 6 976 B left in
`NPIQ_RAM_ENGINE_MAX`. The saw tables are 53 084 B of rodata (XIP flash, not RAM).

**Decision (Carlos, 2026-12-19, the 04-04 checkpoint):**
- the table method; PolyBLEP removed from core/ (it failed the aliasing threshold and costs more);
- V = N = 2 (`NPIQ_CLOUD_VOICES_MAX`, `NPIQ_CLOUD_OSC_MAX`), provisional until the M0 calibration, as the FM's count;
- the pool's worst case at × 2 is the waiver, **948.0** (`CLOUD_POOL_WAIVER` in `tools/cost/cloud_cost.py`):
  `make cost` fails if it grows. `NPIQ_CYC_CLOUD` stays 170; the line is decided at M0;
- RAM code is decided in 04-05, when the app takes the CLOUD.

**After the decision** (one method, V = N = 2): the pool's worst case is **930.3** at × 2 (the voice pick searches 2
voices, not 4, and the step loop has one branch); with no events 615.9; one voice, one saw, no events 157.5. RAM code
of the render path **5 416 B** in 32 functions (against 3 304 B left: to 04-05). `sizeof(npiq_cloud)` 1 148 B (a voice
372 B); cloud.o .text 6 528 B.

### The CLOUD in the render (04-06, 2026-12-19)

The engine plays the CLOUD pool on TRACK 2 (docs/CORE.md, "CLOUD TRACK"). The FM and the CLOUD share one routing
(`route_*`). `make cost` prints, at × 2:

| | cycles/frame | line |
|---|---|---|
| KIT + SEQ | **3 061.3** | 3 063 (was 3 060.9: register allocation in `npiq_render`, within the line) |
| the engine's FM code | **138.9** | `FM_GLUE_MAX` 142.3 (lower: the shared routing's state is laid out small fields first) |
| the FM pool | 846.8 | waiver 846.8 |
| the CLOUD pool, at the engine's event bound | **930.3** | waiver 948.0 |
| the engine's CLOUD code | **84.0** | `CLOUD_GLUE_MAX` 84.0, provisional until the 04-06 checkpoint |
| of which, a patch change (`npiq_cloud_prepare`) | 11.1 | counted in every block, as the FM's |
| **the whole instrument render** | **5 061.3** | `NPIQ_CYC_CEILING − NPIQ_CYC_PLATFORM` = 4 496: **113 %, over** |

How the CLOUD code figure is made:
- It is the chunk path (route + pool call + mix), the call's start (stop, panic, patch), the live take, and the
  three `pools_*` dispatchers' own code.
- Those dispatchers keep the CLOUD's calls out of `npiq_render`, so the KIT + SEQ figure carries none of them.

The whole-render line is printed, not a gate. Each TRACK's line (`NPIQ_CYC_FM` 230, `NPIQ_CYC_CLOUD` 170) is
already over and decided at M0, so the sum is too. The M0 calibration replaces the × 2 factor, and the line is
decided there.

**RAM code (`make app-device`, built and not installed).** The app's wrapper unit has one switch,
`NPIQ_CLOUD_RAM`:
- 0 builds the CLOUD pool in XIP. The audio path calls it through `PLAT_FAR`, and it calls the pitch core (RAM
  code) through `PLAT_FAR` (`NPIQ_CLOUD_FAR`).
- 1 makes the pool RAM code, like the KIT and the FM.

On the host and in `build/target` the calls stay plain, so the cost figures and the hashes are the same either
way.

| `.app_ram` | bytes | against 32 768 |
|---|---|---|
| before (04-03 to 04-05) | 29 464 in 89 functions | 3 304 left |
| CLOUD in XIP (`NPIQ_CLOUD_RAM` 0, the build as committed) | **29 568** in 96 functions | **fits, 3 200 left** (the engine's growth: +104 B) |
| CLOUD as RAM code (`NPIQ_CLOUD_RAM` 1) | **36 032** in 131 functions | **over by 3 264 B** |

In XIP, `fm1.toml ram_code_allow` vouches for the two RAM functions that call into the pool, `cloud_begin` and
`cloud_chunk`. The XIP figure has no cost of its own in the model: the calls through a pointer are a few cycles a
32-sample tick, and the XIP cache misses are what M0 measures.

`sizeof(npiq_engine)` on the target is **19 976 B** of 24 576.

**Decision (Carlos, 2026-12-19, the 04-06 checkpoint):**
- **xip**: the CLOUD pool stays in XIP until M0 (`NPIQ_CLOUD_RAM` 0). No line moves: `NPIQ_RAM_RAMCODE` stays 32 768
  and `NPIQ_RAM_FREE` stays 18 432. The M0 calibration measures the XIP cache's misses on the CLOUD; if they matter,
  the pool moves to RAM code then (`NPIQ_CLOUD_RAM` 1, with the line raised).
- `CLOUD_GLUE_MAX` **84.0** is accepted as the engine's CLOUD figure.
- The whole render at × 2 (5 061.3 against 4 496) is left to M0, with the TRACK lines.

### PITCH per TRACK in the render (04-07, 2026-12-19)

The engine compares each pitched TRACK's PITCH block with the one in force at every call's start and applies a
changed one (docs/CORE.md, "PITCH per TRACK"); a RICOCHET rise rides in each note event; the voices' pitch words are
written once a call. `make cost` counts all of it at × 2, the call's start at its worst: a patch change and the
block's apply on the same TRACK in the same call, plus the compare on every path.

| | cycles/frame | line |
|---|---|---|
| KIT + SEQ | **3 060.5** | 3 063 (was 3 061.3) |
| the engine's FM code (+ `pitch_take`, `pitch_apply` in the patch change, `fm_words`) | **141.3** | `FM_GLUE_MAX` 142.3 (was 138.9) |
| of which, a patch change with the PITCH apply | 68.2 | |
| the FM pool | **848.6** | waiver 846.8: **over by 1.8** (the note's cents: the rise added and the result clamped to MIDI 0..127, a few instructions a note-on) |
| the CLOUD pool | 931.6 | waiver 948.0 |
| the engine's CLOUD code (+ the compare, `cl_pitch_apply` in the patch change, `cloud_words`, `pools_words`) | **87.9** | `CLOUD_GLUE_MAX` 84.0: **over by 3.9** |
| of which, a patch change with the PITCH apply | 13.2 | |
| **the whole instrument render** | **5 069.9** | 4 496: 113 %, over (reported, not a gate) |

Parts (cycles a block of 256): FM `pitch_apply` 576, `pitch_take` 105, `fm_words` 137; CLOUD `cl_pitch_apply` 666,
`cloud_words` 217, the `pools_*` dispatchers' own code 110 (with `pools_words`).

**RAM code (`make app-device`, built and not installed).** `.app_ram` **31 052 B** in 103 functions of 32 768
(1 716 left; was 29 568): the compare, the apply, the words, the rise in the note path. The CLOUD pool is still in
XIP. `sizeof(npiq_engine)` on the target **20 196 B** of 24 576 (was 19 976); `sizeof(npiq_pattern)` 2 608 B (was
2 544; docs/FLASH-MAP.md).

**Decision (Carlos, 2026-12-19, the 04-07 checkpoint):** both accepted. `FM_POOL_WAIVER` 846.8 → **848.6**,
`CLOUD_GLUE_MAX` 84.0 → **87.9**. No line in `core/budget.h` moves; the TRACK lines stay decided at M0.

### The sound block per TRACK (04-08, 2026-12-19)

The engine compares each pitched TRACK's sound block with its own copy at every call's start (`sound_take`: 19
words FM, 13 CLOUD, all compared, copied when they differ) and applies a changed one with the PITCH block in one
`set_patch` (docs/CORE.md, "Sound per TRACK"). `make cost` counts it on every path at × 2. The worst call start is a
sound change, a PITCH change and a factory request on the same TRACK: one `set_patch` with the PITCH apply, as before.

| | cycles/frame | line |
|---|---|---|
| KIT + SEQ | 3 060.5 | 3 063 |
| the engine's FM code (+ `sound_take`, 240 cycles a block) | **143.5** | `FM_GLUE_MAX` 142.3: **over by 1.2** |
| the FM pool | 848.6 | waiver 848.6 |
| the CLOUD pool | 931.6 | waiver 948.0 |
| the engine's CLOUD code (+ `sound_take`) | **89.5** | `CLOUD_GLUE_MAX` 87.9: **over by 1.6** |
| **the whole instrument render** | **5 073.6** | 4 496: 113 %, over (reported, not a gate) |

**RAM code (`make app-device`, built and not installed):**
- `.app_ram` is **31 324 B** in 104 functions of 32 768, so 1 444 left (was 31 052).
- The CLOUD pool is still in XIP.
- `sizeof(npiq_engine)` on the target is **20 592 B** of 24 576 (was 20 196): the two copies and the two pointers.
- `sizeof(npiq_pattern)` is 2 736 B (was 2 608; docs/FLASH-MAP.md).
- The UI's `stage.o` grew from 7 318 to 12 306 B of XIP text (the four figures).

**Decision (Carlos, 2026-12-19, the 04-08 checkpoint):** both accepted. `FM_GLUE_MAX` 142.3 → **143.5**,
`CLOUD_GLUE_MAX` 87.9 → **89.5**. No line in `core/budget.h` moves; the TRACK lines stay decided at M0.

### The tuning bank and MTS (04-09, 2026-12-20)

The render takes a published tuning bank at the start of a call (`bank_take`: one compare of two words; when the UI
published a bank, a 48-word copy). The take sits in `npiq_render` itself, before the pools, so `make cost` counts it
in the render's own composition on its costliest path: **118 cycles a call**, with the copy (docs/PITCH.md).

| | cycles/frame | line |
|---|---|---|
| KIT + SEQ (+ `bank_take`) | **3 061.5** | 3 063 (was 3 060.5): 1.5 left |
| the engine's FM code | 143.5 | `FM_GLUE_MAX` 143.5 |
| the FM pool | 848.6 | waiver 848.6 |
| the CLOUD pool | 931.6 | waiver 948.0 |
| the engine's CLOUD code | 89.5 | `CLOUD_GLUE_MAX` 89.5 |
| **the whole instrument render** | **5 074.7** | 4 496: 113 %, over (reported, not a gate) |

No recorded figure moved. The plan expected the take inside the engine's FM code. It is in the render's own code
because it serves both pools. It is counted once, where the tool finds it, and the instrument line keeps 1.5 cycles a
frame.

**RAM (`make app-device`, built and not installed):**
- `.app_ram` is **31 548 B** in 105 functions of 32 768, so **1 220 left** (was 31 324). The new function is
  `bank_take`, 252 B.
- The MTS parser (`npiq_mts_parse`), `app_sysex` and `npiq_tuning_publish` are XIP `.text`: none is RAM code.
- `sizeof(npiq_engine)` on the target is **20 988 B** of 24 576 (was 20 592): two banks of 192 B, three words.

### The mix bus and the limiter (05-01, 2026-12-20)

`make cost` gives the mix its own part. It is not a gate: the figures go to the 05-01 checkpoint.

The worst case is one block of 256 frames in which:
- every TRACK's block changed, so `signal_take` copies them and `npiq_mix_set` runs ×3;
- the send buses are cleared (`sends_clear`, 256 × 2 stores);
- a 64-sample ramp runs;
- every send is on for the whole block;
- the limiter attacks on every frame (one division each).

| Part | cycles / block | note |
|---|---|---|
| `npiq_mix_set` | 105 | a block's gains from the tables, a ramp started |
| `npiq_mix_sends` | 18 | |
| `signal_take` | 1 780 | compare, copy, SET × 3, SENDS × 3, the clear |
| `bus_chunk` (own code) | 50 | the three calls; it keeps the render's own loop unchanged |
| `npiq_mix_stereo` (KIT) | 6 743 | ramp + sends |
| `npiq_mix_mono` (a pool) | 8 862 | ramp + sends, × 2 |
| `npiq_limit` | 19 765 | every frame over the threshold |

| | cycles/frame × 2 | line |
|---|---|---|
| MIX | **205.4** | `NPIQ_CYC_MIX` 60: 342 % |
| LIMITER | **154.4** | `NPIQ_CYC_LIMITER` 60: 257 % |
| KIT + SEQ (the gate) | **3 062.0** | 3 063 (3 061.5 at 04-09): 1.0 left |
| instrument path (KIT + SEQ + MIX + LIMITER) | **3 421.9** | 3 063 (SEQ + KIT + MIX + LIMITER): over by 358.9 |
| the engine's FM code | 121.5 | `FM_GLUE_MAX` 143.5 (`npiq_mix_mono` is counted in MIX now) |
| the engine's CLOUD code | 67.5 | `CLOUD_GLUE_MAX` 89.5 |
| **the whole instrument render** | **5 391.0** | 4 496: 120 %, over (reported, not a gate) |

`bus_chunk` exists for the model and the code alike. Calling the limiter straight from the chunk changed the register
allocation of the render's whole loop: +172 cycles a block, enough to push KIT + SEQ over its line. One call to one
helper keeps the loop as it was.

**RAM (`make app-device`, built and not installed):**
- `.app_ram` is **33 316 B** in 113 functions of 32 768: **over by 548** (was 31 548). The mix and the limiter
  added 1 768 B. The `packed` layout fits it: SRAM free 349 992 B.
- The two mix tables (1 588 B) are `.rodata` in XIP, read once per changed block (docs/MIX.md), not RAM.
- `sizeof(npiq_engine)` on the target is **23 304 B** of 24 576 (was 20 988): the signal copy, three mix channels,
  two send buses of 1 KiB and the limiter.

**Decision (Carlos, 2026-12-20, the 05-01 checkpoint):**
- Cost: the MIX, LIMITER and instrument-path figures are recorded for M0, like `FM_GLUE_MAX`. No cycle line moves
  and the reserve stays 407.
- RAM code: `NPIQ_RAM_RAMCODE` 32 768 → **36 864**, taken from the free packed RAM (`NPIQ_RAM_FREE` 18 432 →
  14 336). The audio path stays out of the XIP cache's way; `.app_ram` 33 316 B leaves 3 548 B.
- The limiter's aliasing: accepted for now; the 5 ms peak hold (docs/MIX.md) goes to a later plan.

### WEAR (05-02, 2026-12-20)

`make cost` gives WEAR its own part, one line per stage (docs/WEAR.md "Cost"). It is not a gate: the figures go to
the 05-02 checkpoint. Worst case: every stage at 100 %, ramps running, a crackle every tick, a block taken, 9 runs a
block each with a tick, the wow ring zeroed once.

| | cycles/frame × 2 | line |
|---|---|---|
| saturation (ADAA1) | 476.9 | |
| wow/flutter | 178.3 | |
| the ticks (× 9) and the ring zeroed | 114.8 | |
| noise/crackle | 90.4 | |
| bits | 82.4 | |
| compressor | 69.2 | |
| entry (NaN / Inf) | 65.3 | |
| rate | 43.6 | |
| take, run | 14.1 | |
| **WEAR** | **1 135.0** | `NPIQ_CYC_WEAR` 230: 493 % |
| KIT + SEQ (the gate) | 3 061.5 | 3 063: 1.5 left, unchanged |
| **the whole instrument render** | **6 525.6** | 4 496: 145 %, over (reported, not a gate) |

WEAR off is one compare a call; the render's own loop is unchanged (WEAR is called from `bus_chunk`).

**RAM (`make target`, `make app-device`, built and not installed):**
- `sizeof(npiq_wear)` is **724 B** (900 asserted), 512 of them the wow ring. `sizeof(npiq_engine)` is **24 056 B** of
  24 576 (was 23 304): 520 B left for 05-03 and 05-04.
- The pattern is **2 776 B** (was 2 768): the 8 B master block.
- `.app_ram` is **37 680 B** in 126 functions of 36 864: **over by 816** (was 33 316). wear.o is 4 344 B of .text, all
  on the audio path; `exp2` and `sin` were moved out of line for it (−704 B). The `packed` layout fits it: SRAM free
  344 872 B.

**Decision (Carlos, 2026-12-20, the 05-02 checkpoint):**
- Demo heard; the six stages and the macro accepted as built.
- Cost: WEAR 1 135.0 and the whole render 6 525.6 are recorded for M0, like MIX and LIMITER. No cycle line moves and
  the reserve stays 407.
- RAM code: `NPIQ_RAM_RAMCODE` 36 864 → **40 960**, taken from the free packed RAM (`NPIQ_RAM_FREE` 14 336 →
  10 240). `.app_ram` 37 680 B leaves 3 280 B.
- Aliasing: ADAA1 kept (0–19 dB better than the plain curve); the 12 cases over the 04-04 threshold are accepted for
  now, and oversampling or second-order ADAA goes to a later plan. The rate and bits images are the effect.

### The FX: echo and reverb (05-03, 2026-12-20)

`make cost` gives the FX their own part, one line per piece (docs/FX.md "Cost"). It is not a gate: the figures go
to the 05-03 checkpoint. Worst case: both effects running with their inputs open (echo at 120 %, gliding, wow on;
reverb at 8 s, damped), a block taken, 9 runs a block each with a tick, the clearing counted once. The shared pieces
(take, run, ticks, clearing, the converters) are split evenly between the two lines.

| | cycles/frame × 2 | line |
|---|---|---|
| the reverb's loop (diffusers, FDN) | 302.9 | |
| the two decimators | 276.1 | |
| the two interpolators | 209.6 | |
| the echo's loop | 102.2 | |
| the ticks (× 9) | 51.8 | |
| clearing, take, run, frames, decay | 16.6 | |
| **ECHO** | **378.4** | `NPIQ_CYC_ECHO` 120: 315 % |
| **REVERB** | **580.7** | `NPIQ_CYC_REVERB` 140: 415 % |
| KIT + SEQ (the gate) | 3 062.7 | 3 063: 0.3 left |
| **the whole instrument render** | **7 485.9** | 4 496: 167 %, over (reported, not a gate) |

Each effect off costs one compare a call. The converters are half of the FX's cost: running at Fs/2 saves the loops,
but every frame still goes through a decimator and an interpolator.

**RAM (`make target`, `make app-device`, built and not installed):**
- `sizeof(npiq_fx)` is **284 B** on the target (+ 8 B block, 360 asserted). `sizeof(npiq_engine)` is **24 368 B** of
  24 576 (was 24 056): **208 B** left for 05-04.
- The pattern is **2 784 B** (was 2 776): the 8 B FX block.
- The lines are the app's static buffers: echo 45 056 B (`NPIQ_RAM_ECHO` 45 056), reverb 13 568 B
  (`NPIQ_RAM_REVERB` 16 384). `.data+.bss` grows 57 604 → 116 564 B; SRAM free 280 456 B.
- `.app_ram` is **43 124 B** in 141 functions, against `NPIQ_RAM_RAMCODE` 40 960: **over by 2 164** (was 37 680).
  fx.o is 3 340 B of .text, echo.o 402, reverb.o 1 506 (checkpoint).

**Decision (Carlos, 2026-12-21, the 05-03 checkpoint):**
- Demo heard; the order mix → returns → WEAR → limiter kept.
- Cost: ECHO 378.4, REVERB 580.7 and the whole render 7 485.9 are recorded for M0, like MIX, LIMITER and WEAR. No
  cycle line moves.
- RAM code: `NPIQ_RAM_RAMCODE` 40 960 → **45 056**, taken from the free packed RAM (`NPIQ_RAM_FREE` 10 240 → 6 144).
  `.app_ram` 43 124 B leaves 1 932 B.
- Aliasing: the round trip passes; the echo loop's soft clip aliasing at Fs/2 is accepted for now, and first-order
  ADAA on the loop's clip goes to 05-06 with WEAR's saturation.

### PUMP (05-04, 2026-12-21)

`make cost` gives PUMP its own part (`pump_part`, docs/PUMP.md "Cost"). It is not a gate: the figures go to the 05-04
checkpoint. Worst case: a block and amounts taken, a manual hit, `NPIQ_ENGINE_EV_MAX` (63) key events, the live lists
scanned, two TRACKS ducked (the most: the key's own never is; the stereo walk counted for both) with the ramps running, the UI word and a panic. The walk's loop is counted at its
longest path every sample except its key-event block (the attack's division), counted on the 63 event samples.

| | cycles/frame × 2 | line |
|---|---|---|
| walk × 2 (envelope, ramps, gain) | 431.7 | |
| npiq_pump_begin (mask, events) | 17.3 | |
| take, live lists, ducks, end, word, panic | 4.0 | |
| **PUMP** | **453.1** | `NPIQ_CYC_PUMP` 30: 1 510 %, over |
| KIT + SEQ (the gate) | 3 062.4 | 3 063: 0.6 left |
| **the whole instrument render** | **7 939.5** | 4 496: 177 %, over (reported, not a gate) |

Off (depth 0) or idle, PUMP costs one test a chunk.

**RAM (`make target`, `make app-device`, built and not installed):**
- `sizeof(npiq_pump)` is **40 B** on the target (+ 8 B block + the 32 B mask on the stack, 128 asserted).
  `sizeof(npiq_engine)` is **24 452 B** of 24 576 (was 24 368): **124 B** left. On the host (8-byte pointers) it is
  exactly 24 576: the state was compacted to fit (u8 targets, derived values, u16 counters, the mask on the stack).
- The pattern is **2 792 B** (was 2 784): the 8 B PUMP block.
- `.app_ram` is **44 872 B** against `NPIQ_RAM_RAMCODE` 45 056: **184 B** left (was 43 124). The attack and release
  tables are rodata in flash (no exp2 in RAM code); the init-only and UI-only functions are not HOT; and, at the 05-04
  checkpoint (Carlos), the engine's `pump_take` and the block functions it calls (`npiq_pump_set`, `npiq_pump_targets`,
  `npiq_pump_hit`, the table reads) are XIP: they run once a call, and `npiq_render` calls `pump_take` through
  `NPIQ_FAR` (`app/npiq/fm1.toml` `ram_code_allow`). Before that move it was 45 516, over by 460.
- The PUMP cycles (453.1 a frame × 2 against `NPIQ_CYC_PUMP` 30) are recorded for M0, like MIX, WEAR and FX
  (Carlos, 05-04 checkpoint); no cycle line moved.

### The SIGNAL screen's scope (05-05, 2026-12-21)

`make cost` prints the scope tap on its own line (`scope_part`): attached and on, two calls of `scope_tap` a block
(clean before WEAR, worn after the limiter), 64 entries each at a block of 256. It is not a gate: the tap runs only
while SIGNAL page 1 is shown.

| | cycles/frame × 2 | line |
|---|---|---|
| scope_tap × 2 (1 527 cycles a call) | **23.9** | none (reported) |
| `bus_chunk`'s own code (the two `on` tests) | +0.3 in MIX + LIMITER (360.3 → 360.6) | |
| **the whole instrument render** | **7 963.2** | 4 496: 177 %, over (reported, not a gate) |

**RAM (`make target`, `make app-device`, built and not installed):**
- The engine holds one pointer to the app's `npiq_scope`: `sizeof(npiq_engine)` is **24 456 B** of 24 576 on the
  target (was 24 452): **120 B** left. On the host it stays exactly 24 576: `seed` and `mode` moved into 64-bit
  alignment holes (found with `-Wpadded`) to make room for the pointer.
- `npiq_scope` (the on word, the index, the phase, two rings of 256 int16) is **1 036 B**, in the app's `.bss`,
  taken from `NPIQ_RAM_FREE` (6 144 → about 5 100 in practice; the line itself does not move).
- `.app_ram` is **44 928 B** against `NPIQ_RAM_RAMCODE` 45 056: **128 B** left (was 44 872). `scope_tap` is XIP;
  `bus_chunk` (RAM) calls it through `NPIQ_FAR`, so `bus_chunk` is named in `app/npiq/fm1.toml` `ram_code_allow`.
- `.data+.bss` **118 844 B** (+2 184: the scope, the `want` blocks and `ui_signal`); image 235 164 B; free
  276 384 B.

### The phase 5 close (05-07, 2026-12-23)

`make cost`, the parts 05-07 changed, before (the commit before 05-07, built in a scratch worktree) and after. Every
number is the static model's upper bound (every branch counted). **No line moves without Carlos.**

| | before | after | change | line |
|---|---|---|---|---|
| LIMITER (`npiq_limit` + the 5 ms hold) | 154.4 | 178.4 | +24.0 | `NPIQ_CYC_LIMITER` 60 (over since 05-01) |
| ECHO (the loop with ADAA1 on its clip) | 378.4 | 487.4 | +109.0 | `NPIQ_CYC_ECHO` 120 (over since 05-03) |
| SCOPE (D2: every frame compared, the group's peak) | 23.9 | 135.2 | +111.3 | none (reported; only while SIGNAL page 1 is shown) |
| **the whole instrument render** | **7 963.2** | **8 207.6** | +244.4 | 4 496: 183 %, over (reported, not a gate) |

The WEAR saturation options (`tools/alias/wear_options_kernels.c`, estimates, not built; printed by `make cost`):
(c) as built 476.9 (its kernel copy 480.4); (a) ADAA2 2 099.0; (a) with the dry delayed 2 133.4; (b) 2 Fs through the
half-band 1 298.8. docs/ALIASING.md "Phase 5" has the comparison.

**RAM (`make target`, `make app-device`, built and not installed):**
- `sizeof(npiq_engine)` **24 464 B** of 24 576 on the target (+8: the limiter's hold count, the echo clip's ADAA
  history): **112 B** left.
- `npiq_scope` **1 560 B** (was 1 036: the group in progress and the 512 B scratch), in the app's `.bss`.
- `.app_ram` is **45 324 B** against `NPIQ_RAM_RAMCODE` 45 056: **over by 268 B** (was 44 928: +396, the echo's
  ADAA1 +336, the limiter's hold +34, `fx_tick` +20). SRAM is not short: 274 848 B free.
- **Decision (Carlos, 2026-12-23, the 05-07 checkpoint):** `NPIQ_RAM_RAMCODE` 45 056 → **45 568** (+512), taken from
  the free packed RAM (`NPIQ_RAM_FREE` 6 144 → 5 632): `.app_ram` 45 324 B leaves **244 B**. The other recommendations
  accepted: WEAR saturation (c) as built, the hold and ADAA1 kept as measured (the 1 kHz cases and the darker
  repeats accepted), D2 kept. No cycle line moves.
- `.data+.bss` **119 980 B** (+528: the scope); image 238 248 B.
- Stack frames (target objects, before → after): `npiq_echo_run` 28 → 52 B of locals, `scope_tap` +12 B,
  `npiq_limit` +4 B, `bus_chunk` 48 → 56 B. All on the audio path's chain only once.

### The TAPE (06-01, 2026-12-23)

`make cost`, before (a2a478d, the commit before the apply, built in a scratch worktree) and after. Every number is
the static model's upper bound. **No line moves without Carlos.**

| | before | after | change | line |
|---|---|---|---|---|
| TAPE (`tape_part`: begin, play, record, events; docs/TAPE.md "Cost") | — | 851.5 | +851.5 | `NPIQ_CYC_TAPE` 100: 851 %, over (the 06-01 checkpoint) |
| MIX (TRACK 4's mono pass, `signal_take` × 4) | 206.2 | 276.8 | +70.6 | `NPIQ_CYC_MIX` 60 (over since 05-01) |
| PUMP (a third TRACK ducked: the walk × 3) | 453.1 | 669.6 | +216.5 | `NPIQ_CYC_PUMP` 30 (over since 05-04) |
| KIT + SEQ (TRACK 4's loop word, the TAPE's begin call) | 3 061.5 | 3 062.6 | +1.1 | |
| **the whole instrument render** | **8 207.6** | **9 347.3** | +1 139.7 | 4 496: 208 %, over (reported, not a gate) |

The play loop's costliest iteration is 701 cycles a half-rate sample: two four-point reads (the crossfade's old
head), four zone tests and two windows, two head moves, the gain's slew and the half-band interpolator. The steady
path without a crossfade is shorter; the model does not separate it.

**RAM (`make target`, `make app-device`, built and not installed):**
- `sizeof(npiq_engine)` **24 532 B** of 24 576 on the target (+68: the TAPE's pointer, a fourth mix channel and PUMP
  amount, TRACK 4's loop word): **44 B** left.
- `npiq_tape` **1 760 B** on the target (1 768 on the host), and its line **262 144 B** (`NPIQ_RAM_TAPE`: 5.94 s
  mono at Fs/2), both in the app's `.bss`; `tape_line_fits` asserts the line against the budget.
- `.app_ram` **45 444 B** of `NPIQ_RAM_RAMCODE` 45 568: **124 B** left. `tape.c` is XIP. To fit the wiring,
  `npiq_seq_stop`, `npiq_kit_silence` and `npiq_pump_panic` moved to XIP (called through `NPIQ_FAR`, once per stop
  or panic); `npiq_seq_restart` could not (it calls RAM code, and XIP code cannot reach it: relocation truncated).
- `.data+.bss` **383 964 B**; image 243 480 B. SRAM 464 400 B of 475 136: **10 736 B free** (8 192 kept spare).
- **Decision (Carlos, 2026-12-24, the 06-01 checkpoint):** the TAPE's 851.5 accepted as reported until the M0
  calibration (as FM and CLOUD); the RAM margins and the three XIP moves accepted. No budget line moves.

### TAPE slices (06-02, 2026-12-24)

`make cost`, before (30f754e, the audit commit, built in a scratch worktree) and after. Every number is the static
model's upper bound. **No line moves without Carlos.**

| | before | after | change | line |
|---|---|---|---|---|
| TAPE (`tape_part`) | 851.5 | 1 022.4 | +170.9 | `NPIQ_CYC_TAPE` 100: 1 022 %, over (reported, the 06-02 checkpoint) |
| of which: the play loop's costliest half-rate sample | 701 | 831 | +130 | the landing block: one scan iteration, the skip and held tests, the slice gain's slew |
| of which: TRACK 4's event scans, `NPIQ_ENGINE_EV_MAX` iterations a chunk in all | — | 8.4 | +8.4 | |
| of which: `tape_slice` × 5 a chunk (A2: one a crossfade, plus the loop start's sample) | — | 3.6 | +3.6 | |
| KIT + SEQ | 3 062.6 | 3 062.6 | 0 | 3 063 |
| **the whole instrument render** | **9 347.3** | **9 518.2** | +170.9 | 4 496: 212 %, over (reported, not a gate) |

The model counts the landing block on every half-rate sample at its costliest path (a scan step, a skip, a hold and
the slice gain's slew), although a chunk has at most 63 events and 5 slices. A model counting it per event would be
tighter; it is not built.

### TAPE glitch (06-03, 2026-12-25)

`make cost`, before (06-02's numbers, db9887a) and after. Every number is the static model's upper bound. **No line
moves without Carlos.**

| | before | after | change | line |
|---|---|---|---|---|
| TAPE (`tape_part`) | 1 022.4 | 1 147.2 | +124.8 | `NPIQ_CYC_TAPE` 100: 1 147 %, over (reported, the 06-03 checkpoint) |
| of which: the play loop's costliest half-rate sample | 831 | 860 | +29 | the gesture's take test, the sounding head's speed s × gk and the old head's s × ok |
| of which: `tape_glitch_step` every half-rate sample (GSTEP) | — | 85.0 | +85.0 | the flow head's move, the window check, a wrap's crossfade |
| of which: events (a gesture word added) | 3.6 + 0.8 | 6.0 | +1.6 | `tape_glitch` once a block |
| KIT + SEQ | 3 062.6 | 3 062.6 | 0 | 3 063 |
| **the whole instrument render** | **9 518.2** | **9 643.1** | +124.9 | 4 496: 214 %, over (reported, not a gate) |

The gesture's step is out of line (NOINLINE `tape_glitch_step`). Inline, its branches made a backward jump that
`tape_part`'s loop classifier counted as a third inner loop, and the model failed. Out of line, the classifier's
expected counts (3 event scans, 1 clearing) are unchanged, and the step is counted on purpose: GSTEP, on every
half-rate sample at its costliest path (06-03-AUDIT S2).

The TAPE key first went through `take_notes` as a live event at offset 0, as a KIT key. Any code there (also in
`pools_live`) moves `npiq_render`'s register allocation, and KIT + SEQ went to 3 064.0–3 064.5 against its line
3 063. The key now reaches the TAPE as one word written by `npiq_note_push` (UI side) and taken by `npiq_tape_begin`
(BEGIN 1.4 → 1.7), so KIT + SEQ is unchanged, bit for bit in the model.

### TAPE punch (06-06, 2026-12-26)

`make cost`, before (06-05, the same as 06-03) and after. Every number is the static model's upper bound. **No line
moves without Carlos.**

| | before | after | change | line |
|---|---|---|---|---|
| TAPE (`tape_part`) | 1 147.2 | 1 199.9 | +52.7 | `NPIQ_CYC_TAPE` 100: 1 200 %, over (reported, the 06-06 checkpoint) |
| of which: the play loop's costliest half-rate sample | 860 | 904 | +44 | the punch counters (pw_left, tail), the tail in the write's plan and in `writing`, the seam's weight 1 + pw × (dub − 1) |
| of which: the record loop's costliest half-rate sample | 119 | 136 | +17 | the punch weight (snapshot, its count, the pw = 1 test, the faded write) |
| of which: BEGIN | 1.7 | 3.0 | +1.3 | the punch's start (was, wasp, three branches) |
| KIT + SEQ | 3 062.6 | 3 062.6 | 0 | 3 063 |
| **the whole instrument render** | **9 643.1** | **9 695.8** | +52.7 | 4 496: 216 %, over (reported, not a gate) |

The plan estimated about +1.5 cycles/frame ×2, counting only the write's few operations. The model is coarser in two
ways:
- It counts the seam's branch on every half-rate sample. That branch, the write at position 0 with its new
  1 + pw × (dub − 1), runs once a loop.
- It counts the faded write's branch on every sample of the record loop, although that branch runs only during the
  32 samples of a fade.

The measured cost waits for M0 (decision 3a of 06-05). B, the decimator running while the TAPE plays disarmed, adds
nothing to this bound, which already counts the armed path.

### The TAPE on the screens (06-04, 2026-12-25)

No audio code changed: `make cost` is the same as 06-03, number for number (TAPE 1 147.2; KIT + SEQ 3 062.6;
the whole instrument render 9 643.1).

**UI time (host, `-O2`, mean of 3 000 draws; the device's UI cost is measured at M0):**

| scene | band 0 | band 1 | band 2 | band 3 | band 4 | band 5 | µs |
|---|---|---|---|---|---|---|---|
| sound-tape | 4.3 | 3.6 | 4.2 | 2.0 | 3.7 | 2.1 | |
| sound-tape-glitch | 4.0 | 2.9 | 4.3 | 3.3 | 4.6 | 2.1 | |
| stage-tape | 2.6 | 1.7 | 0.7 | 1.1 | 5.5 | 2.3 | |
| time-tape | 2.5 | 4.0 | 3.8 | 0.4 | 0.4 | 2.1 | |

`ui_render --bench 2000` (the wear pass at WEAR 100 and the meter on the busiest band): sound-tape 15.1 + 6.2 µs,
sound-tape-glitch 15.9 + 6.0, stage-tape 20.9 + 6.1, time-tape 17.0 + 6.0. The wave makes these bands the busiest
yet (up to 1 640 data px against 277 on sound-fm), so the wear pass is the costliest part of a TAPE band, as before.
The scan (`live_tape_scan`) reads 1/8 of the loop a UI cycle: at most 16 384 samples of the line, in the main loop.

**RAM (`make target`, `make app-device`, built and not installed):**
- `.app_ram` **45 464 B** (unchanged): every new function is in XIP.
- `ui` (the app's UI state, now with `ui_tape`: 256 peak bytes, the heads and the settings; the scan state) is
  **5 204 B** in `.bss`. SRAM free **10 224 B** (was 10 544: **−320 B**, the plan's target ≤ 600 B; 8 192 kept spare).
- `live_stage_init`'s `static const ui_stage zero` is in flash (`t`, 4 324 B), not RAM (06-04-AUDIT S1).
- Image 249 688 B (was 246 136: +3 552 B of code and constants in flash).

### Calibration [M0]

After M0, in 02-05: read `C0_TL_CKCNT` (fm1-base `bsp/chip/fm1_perf.h`, 360 031 counts a ms measured)
before and after `app_render`, over many blocks, with the probe. The ratio measured ÷ estimated becomes
the calibration factor, and `NPIQ_COST_UNCERTAINTY` is replaced by it plus a margin. Nothing here is run
before M0.

## Plan 07-01 (SCENES A/B with morph)

- `.app_ram` **45 756 B** against `NPIQ_RAM_RAMCODE` 45 568: over by 188 B (was 45 464: +292; npiq_pmod_set +64,
  route_seq_note +48, pitch_apply +42, pitch_take +30, route_live +26, route_chunk +26, npiq_pmod_cfg_clamp +20, the
  rest under 12 each). The mute select (npiq_mix_gains), the cents on the note's event (engine routing) and the
  offset shift in npiq_pmod_set are on the audio path; scene.c is XIP.
- **Decision (Carlos, 2026-12-26):** `NPIQ_RAM_RAMCODE` 45 568 → **46 080** (+512): 324 B left. NPIQ_RAM_FREE 5 632 → 5 120.
- `sizeof(npiq_engine)` on the target 24 564 of 24 576 (+32: the pmod's offset, 8 voices).
- Cost: FM pool 848.6 (waiver 848.6), engine FM code 123.1 of 143.5, CLOUD pool 931.6 of 948.0, engine CLOUD code
  69.2 of 89.5, KIT + SEQ 3 062.7 of 3 063. A first version added the offset at each pmod tick (pool 849.1, over the
  waiver); the cents now ride the note's event.


## Plan 07-03 (MIDI over USB)

Nothing installed; `make app-device` builds only. **No line moved.**

**Cost** (`make cost`, static upper bounds, every branch counted; reported against `NPIQ_CYC_RESERVE` 407, not a
gate):

| | cycles/frame x2 |
|---|---|
| KIT + SEQ (line 3 063) | 3 062.6 (was 3 062.7) |
| the core's MIDI tap, every event bound full (88 distinct frames a chunk) | 147.8 |
| the app's `midi_take` (`tools/cost/midi_cost.py`: 24 entries, all pool events, 40 FIFO pops, 72 offs) | 211.7 |
| **MIDI, both** | **359.5 of the reserve's 407** |
| `app_tick_fast`, 4 packets (`plat_midi_rt` not counted: fm1-base's) | 241 cycles a tick, 10 000 a second |

**RAM:**
- `sizeof(npiq_engine)` 24 568 of 24 576 on the target (+4: the tap's pointer).
- `.app_ram` 45 852 of 46 080 (+68: `instrument_chunk`'s tick read and call, the `route_*` marks).
- SRAM free **8 208 B** (8 192 kept spare: **16 B** over the line). MIDI's RAM in `.bss`:
  - `mo`, the out ring and its state, 800 B;
  - the tap's 24 entries of 6 B, 144 B;
  - `mid`, MIDI in and CC, about 190 B.
- The first build had 7 856 B free (−336 under the line). The short-off FIFO went from 32 to 16 entries and the CC
  queue became one pending byte per mapped value: 8 096 B free, still 96 under.
- **Decision (Carlos, 2026-12-26, option (a)):** the tap's `frame` is 16 bits (6 B an entry; a render call is at
  most 65 535 frames for the tap) and the tap holds 24 entries a call (8 kept for offs): 8 208 B. A denser block
  drops its extra note ons from MIDI out only, counted.
- The other options, not taken: (b) the ring 64 → 32 and the owed notes per TRACK 16 → 8; (c) `pool_spare` 8 192 →
  7 680.

## Plan 07-04 (external clock, the TAPE's USB source)

Nothing installed; `make app-device` builds only.

**Lines moved (Carlos, 2026-12-27, option (a1) at the 07-04 STOP):** `NPIQ_CYC_SEQ` 240 → **248**, from the 6
unallocated cycles and 2 of the reserve (`NPIQ_CYC_RESERVE` 407 → **405**, 8.27 % of the ceiling; its floor in
`tests/test_core.c` 8.3 % → 8.2 %). `NPIQ_CYC_UNALLOCATED` is now 0. The other options, not taken: 8 of the reserve
(floor 8.1 %); the 6 unallocated alone with `take_transport`'s branches counted as exclusive in the model.

**Cost** (`make cost`, static upper bounds, every branch counted):

| | cycles/frame x2 |
|---|---|
| KIT + SEQ (line 3 063 → **3 071**) | **3 069.1** (was 3 062.6): `npiq_seq_restart_at`, 776 cycles in the block of a start at a tick (two divisions a TRACK), counted with `npiq_seq_restart` and `npiq_seq_stop` |
| MIX (line 60, over since 05-01) | 277.5 (was 277.1) |
| TAPE (line 100, over since 06-01) | **1 304.8** (was 1 199.9): the usb source's worst block, the monitor 26.2 + the mono record 232.8 in place of the bus record's 154.3 |
| MIDI, the core's tap + `midi_take` | 359.5 of the reserve's **405** |
| the whole render (not a gate, M0) | 9 811.2 of 4 496 (218 %; was 9 699.5) |

The cost tools: the objdump does not know the FPU's 4-byte instructions (`3f e5` …) and decoded their second half
as an instruction of its own, once as `call r0`; `target_cost.parse` now joins the two halves into one instruction
(the HEAD's report is byte-identical with it). `midi_cost.py` reads the reserve from `core/budget.h`.

**RAM:**
- `sizeof(npiq_engine)` **24 572** of 24 576 on the target (+4: `start_tick`).
- `.app_ram` **46 064** of 46 080 (+212: the render's calls to `clockin`, the USB block, `npiq_render_start_at`).
- SRAM free **12 464 B** (8 192 kept spare; was 8 208): the TAPE at 248 KiB (− 8 192, decision 7) less the USB
  route's block (`NPIQ_RAM_USB_ROUTE` 2 048).
- `clockin`, in `.bss`: **1 188 B** on the target. The line fit's window (2 × 48 words), the external pulses' ring
  (2 × 64 words), the internal pulses' ring (2 × 8 words), the rest state and counters.

## Plan 07-05 (LAYER legends, HOME help, the breathing dim layer)

Nothing installed; `make app-device` builds only. No line moved; `core/` and `platform/` unchanged, so `make cost` is
identical.

**RAM:**
- `.app_ram` **46 064** of 46 080 (unchanged: the legends, the help and the breath run from the main loop, in flash).
- SRAM free **12 432 B** (was 12 464; 8 192 kept spare): − 32 B of `.bss`. These are the overlay's fields in
  `ui_stage` (`ovl`, `hi`, `blk`) and the app's LAYER, HOME and breath state, in the plan's 64-byte line.
- The legend and help tables and the breath's 64 entries are const, in flash: 9 legends + 10 help tables of 16
  blocks (12 B each) and 128 B.

**The main loop:** `plat_dim_ns` is called only when the breath's step changes. In 6 s that is at most 97 calls,
and over the 20 s of `leds.txt` 331 (`expect dim_calls`). A legend redraws bands 1-4 as one edit does: two bands
per UI cycle, at most (`legend.txt`: `bands_max 2` while playing).


## Plan 07-06 (SETUP, the tempo control, the opening)

Nothing installed; `make app-device` builds only. `core/` and `platform/` unchanged, so `make cost` is identical.

**RAM:**
- `.app_ram` **46 064** of 46 080 (unchanged: SETUP, the tempo, the opening and the new MIDI checks run from the main
  loop or the render's existing XIP paths, in flash).
- SRAM free **12 384 B** (was 12 432; 8 192 kept spare): the `.data` + `.bss` span grew **48 B**. The symbols grew
  29 B: `ui` + 24 (SETUP's cursor, top, origin and flags, 4 B; the opening's state, band, pass time (16 bits) and
  first-frame time, 8 B; `ui_stage.setup`, 12 B), `midi_off_rt` + 1, the merged statics + 4. The other 19 B are
  alignment between the sections. The plan's line was 32 B, crossed by the span (48), not by the symbols (29):
  **Carlos (2026-12-28, (a)): the 07-06 line is 48 B**; the 8 192 B spare holds with 4 192 B to spare.
- The opening's tables (Q14 cos / sin, 26 B), SETUP's row table and the new help block are const, in flash.

**The main loop:** the opening draws two bands a frame and nothing else on the screen meanwhile (`bands_max 2`);
inputs are polled every frame. SETUP redraws only the rows that changed.

## Plan 07-07 (the phase 7 close)

Nothing was installed; `make app-device` only builds. `core/` and `platform/` are unchanged, so `make cost` is
identical.

**RAM:**
- `.app_ram` is **46 064** of 46 080, unchanged: the retry runs from the main loop, in flash.
- SRAM free is **12 352 B**, down from 12 384, with 8 192 kept spare. The `.data` + `.bss` span grew by **32 B**:
  `up_wait`, the waiting KEYS key-ups (FM and CLOUD × 128 notes, 1 bit each). This is within the plan's 32 B line.
- The image grew from 284 788 to 285 172 B: +384 B of main-loop code (the retry, and the erase gate after the
  review).

**The main loop:** at most 256 bit tests per frame, and the retry stops at the first refusal.

### Measuring on the FM-1 (plan 08-01, 2026-12-28)

The measuring build gives the render's real cost a frame (docs/APP.md "Measuring build"). This plan only builds the
measurement; 08-02 records it and decides the calibration. No budget line moves here.

The figures to compare with come from `make cost`'s static model. They are x2: the model's figure with its
uncertainty factor, cycles a frame. The model counts the render's own code; the platform's share (NPIQ_CYC_PLATFORM,
400) is outside the probe.

| State | What the model sums | Model x2 | Model x1 | Against the deadline (8 160) |
|-------|---------------------|----------|----------|------------------------------|
| idle (stopped) | probe mode: the loops at their minimum | 209.1 | ~105 | 2.6 % |
| W1 | KIT + SEQ 3 069.1, MIX + LIMITER 455.9 | 3 525.0 | ~1 763 | 43 % |
| W2 | W1 + FM 972.0 | 4 497.0 | ~2 249 | 55 % |
| W3 | W2 + CLOUD 1 001.1 | 5 498.1 | ~2 749 | 67 % |
| W4 | W3 + WEAR 1 135.0, FX 1 068.5, PUMP 669.5, TAPE 1 304.8, SCOPE 135.2 | 9 811.2 | ~4 906 | 120 % |
| demo | no figure of its own: it lies between idle and W3 (no WEAR, FX or TAPE at full) | — | — | — |

How to read it:

- **W4 over the deadline at x2.** The model says the level may not be playable. The device session climbs the levels
  and stops at the first one with late halves (`xruns`).
- **The calibration factor** is measured / model x1, per state. It holds for this build only, since the XIP layout
  moves with every build.
- **The ceiling** (4 896, NPIQ_CPU_CEILING_PCT 60 %) is the line the budget keeps. The deadline (8 160) is where
  audio breaks.

