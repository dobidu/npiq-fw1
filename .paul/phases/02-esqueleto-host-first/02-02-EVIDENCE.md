# 02-02 Evidence — CPU and RAM budgets, static estimator, store map

All runs on 2026-12-12, WSL2, from `make clean`. Nothing touched the FM-1. The tools are those listed in
02-01-EVIDENCE.md, plus the JieLi `ld` and `objdump` (objdump sha256 `f7e449e2c8001d5ed4493a45d1f5f304c8910418e4074acdc8715079ef64e08a`).

## Decision taken in planning

The CPU ceiling for AC-09 is **60 % + FELUCCA_UAC_DEEP** (Carlos, 2026-12-12, AskUserQuestion; options
offered: 40 % with no deep ring, 60 % + deep, 75 % + deep).

## Results by acceptance criterion

| AC | Check | Result |
|---|---|---|
| AC-1 | `NPIQ_CYCLES_PER_FRAME` = 8 160; `NPIQ_CYC_CEILING` = 4 896 (test + python) | pass |
| AC-1 | split: 13 lines summing to 4 370, 526 unallocated, reserve 500 ≥ 10 %, a separate platform line of 400 | pass (test and compile-time check on host **and** JieLi target) |
| AC-1 | `check_budget_doc.py`: 35 doc rows = budget.h | `budget doc ok: 35 rows` |
| AC-1 | doc drift caught (self-test: one number changed, one unknown macro) | both caught |
| AC-2 | `make cost` on the probe | **206 cycles/frame = 4.2 %; × 2 = 412 = 8.4 %**, within the ceiling |
| AC-2 | the report records the objdump, ELF and object sha256s and the cost table, every entry marked unmeasured | yes (`build/target/cost.txt`) |
| AC-2 | class totals = per-frame total (74+46+32+22+12+7+7+6 = 206) | pass |
| AC-2 | estimator tests (`python3 -I -m unittest`): classification, brace lines, loop body, callees ×2, tail call, no loop, unknown call, indirect call, a loop in a callee with and without `--trips` | 8 tests OK |
| AC-2 | per-frame entry with no loop (`npiq_out_sample`) | `FAIL … cannot locate the per-frame body`, exit 1 |
| AC-3 | RAM table, packed: 448 512 of 475 136 B used, **26 624 free** | pass (test + compile-time check) |
| AC-3 | fixed layout at TAPE 256 KiB: pool needs 355 328 > 344 064 (11 264 B short); TAPE that fits = 250 880 B (5.69 s) | shown in BUDGETS.md → **packed chosen** |
| AC-3 | TAPE 256 KiB mono 16-bit at Fs/2 = 5.94 s ≥ 4 s; canvas 240 × 48 = 23 040 ≤ 24 KiB | pass |
| AC-3 | `sizeof(npiq_engine)` 24 ≤ `NPIQ_RAM_ENGINE_MAX` 24 576, host and target | pass |
| AC-3 | stacks listed: main 24 320, irq 7 936 (fm1-base defaults; the render runs on the irq stack) | yes |
| AC-4 | `check_store_map.py docs/FLASH-MAP.md` | `store map ok: 11 entries, 54 sectors of 73` |
| AC-4 | `--self-test`: misaligned, outside the area, overlap, boot, app slot, update staging, key_mac, not whole sectors (PLATFORM); factory voices, factory settings sector (UNIT_0xB36014) | all 10 caught, each under its own rule set |
| AC-4 | project estimate 9 680 B → 12 KiB `plat_file` (room 12 256 B, +26 %); store objects ≤ `PLAT_STORE_MAX` 3 840 | yes |
| AC-4 | what the first install writes, compared with the template's map; frozen-at-release note | in FLASH-MAP.md |

Overall: `make test` (69 checks, gcc + clang, golden `d065e8d6…` unchanged), `make sanitize` (69 checks
× 2), `make target` (no warnings, symbols ok) and `make cost` all exit 0.

## Facts checked in fm1-base (read only, pinned 146c05c)

| Fact | Where |
|---|---|
| The canvas `cv_px[240 × 144]` is in `.pool` (69 120 B: the template's 68 KB pool) | `device/gfx.c:18-22` |
| A render under ~40 % keeps the UAC ring fed; `FELUCCA_UAC_DEEP` = 1 024 frames, +5.8 ms | `bsp/chip/usb.c:318-335` |
| `ram_layout = "packed"`: 464 KiB with 8 KiB spare; fixed = 32 + 96 + 336 KiB; stacks 24 320 / 7 936 | `tools/build.py:246-253` |
| `PLAT_STORE_MAX` 3 840; objects at the data area or Felucca's pairs; `plat_file` A/B with a 32-byte head | `include/plat.h:845-886` |
| `plat_file_*` is built only with `companion = true` (`unity.c` includes `companion.c` under `FM1B_COMPANION`); the template has it | `device/unity.c:623`, `template/fm1.toml:10` |
| `OBJ_PANEL` is written only by the OCT− + OCT+ power-on calibration | `device/panel.c:103`, `device/main_fm1.c:1605` |
| Linking core/'s objects with the JieLi `ld` resolves every call (an unlinked `.o` shows `call 0`) | `make cost` |

## Deviations

| # | What | Why |
|---|---|---|
| D1 | Projects are `plat_file` files, not store objects or a pool | A project (~9.7 KB) exceeds `PLAT_STORE_MAX` (3 840 B); a file keeps it whole, power-cut safe, CRC-checked |
| D2 | `tests/sizeof_engine.c` also carries the compile-time budget checks | So the target compiler checks the budget too |
| D3 | `make cost` links an ELF (`build/target/cost.elf`) | Calls in an unlinked object don't name their target |
| D4 | A third rule set, `NPIQ` (everything in the data area), beside `PLATFORM` and `UNIT_0xB36014` | npiq's own, stricter rule; kept separate |
