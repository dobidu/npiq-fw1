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
| `NPIQ_CYC_RESERVE` | 500 | general reserve (≥ 10 % of the ceiling) | worst cases: every voice starting in the same frame, parameter changes |
| `NPIQ_CYC_SEQ` | 120 | clock ≥ 1/384, sequencer, DRAG/JITTER/RICOCHET scheduling | runs once per block (`npiq_seq_block`), not per frame; 03-01 estimate 35 (below) |
| `NPIQ_CYC_KIT` | 880 | 8 mono instruments | ~110 each: a sine with pitch envelope, or FM, or noise + filter, plus an envelope |
| `NPIQ_CYC_FM` | 800 | 4 voices × 6 operators | ~30 per operator (phase, polynomial sine, envelope, modulation) + ~20 per voice. With 4 operators instead, the same 800 buys ~6 voices. The choice is open (phase 4) |
| `NPIQ_CYC_CLOUD` | 520 | 4 voices | 3 detuned oscillators (~25 each), one filter (~45), DRIFT (~10) |
| `NPIQ_CYC_TAPE` | 120 | 1 mono track | recording at Fs/2, varispeed playback with interpolation |
| `NPIQ_CYC_MIX` | 80 | 4 TRACK gains, pan, sends | |
| `NPIQ_CYC_PUMP` | 40 | ducking from a key TRACK | one envelope follower, one gain |
| `NPIQ_CYC_WEAR` | 400 | the master chain, stereo | saturation, rate, bits, wow/flutter, noise, compressor, each stage ~30 per channel |
| `NPIQ_CYC_ECHO` | 180 | tape echo, mono line | modulated read with interpolation, loop filter, saturation |
| `NPIQ_CYC_REVERB` | 250 | small FDN or Schroeder, on a send | 4 lines at Fs/2 |
| `NPIQ_CYC_LIMITER` | 80 | output limiter | stereo, look-ahead free |
| `NPIQ_CYC_ALLOCATED` | 4370 | | sum |
| `NPIQ_CYC_UNALLOCATED` | 526 | | ceiling − sum: the first place a part over its line takes from |

The per-part costs assume single-precision float on the FPU, code in RAM (`PLAT_RAM_CODE`), and no
libm (polynomials instead: docs/CORE.md). They are design guesses. The ×2 rule below keeps them honest.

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
| `NPIQ_RAM_RAMCODE` | 24576 | RAM code | the audio path as `PLAT_RAM_CODE`, out of the XIP cache's way (plat.h). Estimate; the build reports it |
| `NPIQ_RAM_ENGINE_MAX` | 24576 | .bss | `npiq_engine`: voices, sequencer, effects' state (not their delay lines). Today 24 B; a test fails above this |
| `NPIQ_RAM_PROJECT` | 12288 | .bss | the working project (format estimate in docs/FLASH-MAP.md) |
| `NPIQ_RAM_CANVAS` | 23040 | pool | `APP_CANVAS_PX` = 240 × 48 RGB565 (≤ 24 KiB, HANDOFF §4.8; a band is drawn in strips) |
| `NPIQ_RAM_TAPE` | 262144 | pool | 256 KiB: mono, 16-bit, Fs/2 (22 059 Hz) = **5.94 s** (≥ 4 s, HANDOFF §5.1) |
| `NPIQ_RAM_ECHO` | 45056 | pool | 44 KiB: mono, 16-bit, Fs/2 = 1.02 s of echo |
| `NPIQ_RAM_REVERB` | 16384 | pool | small FDN lines, 16-bit, Fs/2 |
| `NPIQ_RAM_PACKED_SPARE` | 8192 | | kept by the build |
| `NPIQ_RAM_USED` | 448512 | | sum |
| `NPIQ_RAM_PACKED_TOTAL` | 475136 | | 464 KiB |
| `NPIQ_RAM_FREE` | 26624 | | 26 KiB left |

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
  bound on any one path.
- **It stops rather than guesses** on: an indirect call or jump, a call to a symbol it cannot see, a loop in
  a callee without `--trips FUNC=N`, or an entry function without exactly one loop.
- **The cost table:** 1 cycle an instruction; branch, call and return 2; push and pop 1 per register;
  divide and float divide 16; 32×32→64 multiply 2. Every entry is marked unmeasured. Paired issue
  (`#` in the listing) is ignored, so the count errs high.
- **Not modelled:** the pipeline, the caches, XIP misses (code in flash). The audio path is meant to run from
  RAM (`PLAT_RAM_CODE`, 02-04) so that XIP misses don't apply. Stalls on data are not modelled either.
- **The report records** the objdump binary's sha256, the ELF's and each object's, so a number can be
  reproduced.

### Result for the 02-01 probe (2026-12-12)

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
can bunch steps for one block. That is a one-block event, inside the reserve. RICOCHET (03-02) adds its own
scheduling and gets its own bound then.

### Calibration [M0]

After M0, in 02-05: read `C0_TL_CKCNT` (fm1-base `bsp/chip/fm1_perf.h`, 360 031 counts a ms measured)
before and after `app_render`, over many blocks, with the probe. The ratio measured ÷ estimated becomes
the calibration factor, and `NPIQ_COST_UNCERTAINTY` is replaced by it plus a margin. Nothing here is run
before M0.
