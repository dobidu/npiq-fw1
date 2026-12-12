---
phase: 02-esqueleto-host-first
plan: 01
subsystem: core
tags: [c99, core, host-first, golden, block-independence, rt-safety]
requires:
  - phase: 01-reconhecimento-e-seguranca
    provides: JieLi toolchain in ~/.jieli, fm1-base pinned (target flags, app_render contract, mul64 pattern)
provides:
  - core/ C99 skeleton (npiq_init / npiq_render, app_render-shaped), test probe, output stage
  - host renderer build/<cc>/npiq_render (24-bit stereo WAV)
  - make test / sanitize / target / golden; protected golden d065e8d6…
  - docs/CORE.md (contract and rules for every file in core/)
affects: [02-02 budgets, 02-04 app integration, phase 3 sequencer and KIT]
key-files:
  created: [core/npiq.h, core/engine.h, core/engine.c, core/util/rng.h, core/util/fixed.h, core/util/fixed.c, core/voice/probe.h, core/voice/probe.c, core/mix/out.h, core/mix/out.c, host/wav.h, host/wav.c, host/render.c, tests/t.h, tests/test_core.c, tests/check_core_symbols.sh, tests/check_wav.py, tests/sizeof_engine.c, tests/golden/fixture.sha256, tests/golden/fixture.wav, tests/golden/README.md, Makefile, docs/CORE.md, .paul/phases/02-esqueleto-host-first/02-01-EVIDENCE.md]
  modified: []
key-decisions:
  - "Golden bit-exact on the host across gcc and clang; host-vs-device tolerance set after M0"
  - "Event timing by countdown, never an absolute sample counter"
  - "Clamp in float before float->int; NaN -> 0"
duration: ~1.5h, 2026-12-12
completed: 2026-12-12T16:00:00-03:00
description: "core/ C99 skeleton with an app_render-shaped render, test probe, protected golden (gcc = clang), block-size independence, symbol checks on host and target, RT review approved with S3"
type: Summary
about: "npiq FW-1"
---

# Phase 2 Plan 01: core/ C99 skeleton + host render + golden — Summary

**`core/` builds clean with gcc, clang and JieLi clang 4.0.1. The 10 s fixture has one hash on both host
compilers (`d065e8d6…`). The output does not change by a single bit when the render is split into other
block sizes. The audio-path rules are checked by symbol on host and target. One command, `make test`, runs all of it.**

## Acceptance Criteria Results

| Criterion | Status | Notes |
|---|---|---|
| AC-1: compiles everywhere, zero warnings, standard headers only | Pass | gcc 13.3, clang 18.1 (`-pedantic -Wall -Wextra -Werror`), JieLi clang 4.0.1 (target flags + `-Wextra`); only `<stdint.h>` |
| AC-2: deterministic render = golden | Pass | 10 s, seed 0x6E706971 → `d065e8d61708307dcf84e793b7d7e8a0a68a0d2ea2261a789f106142566ef42e`, in-test and `sha256sum`, gcc = clang; seed+1 differs; sha256 self-tested; `FLT_EVAL_METHOD` 0; Python `wave` reads the file; golden refuses overwrite |
| AC-3: block-size independence | Pass | 1/7/64/128/1000, mixed cycle and random 1..512 bit-identical to 256, in the tests and through the CLI; a click starts mid-block for every size except 1 (vacuous); countdown timing |
| AC-4: no forbidden symbols, sanitizers, RT review | Pass | symbol check on 3 object sets (mutation-tested); ASan+UBSan+float-cast-overflow clean on gcc and clang; RT review 0 S1 / 0 S2 / 3 S3 → approved with S3 |
| AC-5: output range and master | Pass | ±8 388 607; master 0 silence, 4096 unity, >4096 as 4096; ±Inf/huge clamp, NaN → 0; n = 0 no-op; no denormals |

## What Was Built

| File | Purpose |
|---|---|
| `core/npiq.h`, `core/engine.{h,c}` | public API: `npiq_init`, `npiq_render(e, lr, n, master_q12)` (app_render shape); state in a caller-owned 24-byte `npiq_engine` |
| `core/voice/probe.{h,c}` | test fixture: 220 Hz polynomial sine + seeded noise clicks by countdown, envelope floor 1e-6 |
| `core/mix/out.{h,c}` | float → 24-bit int32: NaN → 0, clamp in float, round half away, master saturated at 4096 |
| `core/util/rng.h`, `core/util/fixed.{h,c}` | xorshift32; the one `noinline` 32×32→64 helper; compile-time phase increment |
| `host/wav.{h,c}`, `host/render.c` | WAV writer and `npiq_render` CLI (`--seed --seconds --block|--random-blocks --master --out`) |
| `tests/test_core.c`, `tests/t.h` | 61 checks: environment + sha256 vectors, RNG, mul64, output stage, master, n = 0, denormals, block independence, determinism + golden |
| `tests/check_core_symbols.sh` | forbidden references (alloc, I/O, threads, libm, double soft-float) and writable globals, for any `nm` |
| `tests/check_wav.py` | independent WAV format check |
| `tests/golden/` | `fixture.sha256` (10 s), `fixture.wav` (2 s), `README.md` (history) |
| `Makefile` | `test` (gcc + clang + agreement), `sanitize`, `target`, `golden` (protected), `clean` |
| `docs/CORE.md` | render contract and the eight rules for core/ |

## Deviations

| # | What | Impact |
|---|---|---|
| D1 | First golden `31a88f45…` discarded before commit; click level 0.3–1.0 → 0.2–0.6 | The fixture clipped. Corrected before anything was recorded; history starts at `d065e8d6…` |
| D2 | `core/util/fixed.c` and `tests/sizeof_engine.c` beyond `files_modified` | Needed (separate TU for `noinline`; target sizeof) |
| D3 | `NPIQ_MASTER_UNITY` in the public header | The host renderer uses it without core/ internals |
| D4 | `-Wextra` added to the target flags | Stricter; zero warnings |

## Deferred / Concerns

- RT-02: three out-of-line calls per frame. Measure in 02-02, then inline if it matters.
- RT-03 / deferred issue: pi32v2 FTZ unverified. The floor rule covers it until it can be measured after M0.
- The host-vs-device golden tolerance needs the device (M0).
- CI (GitHub Actions running `make test target`) is deferred by the audit; revisit once 02-04 has an app build.

## Next

Plan 02-02: CPU/RAM budgets at 360 MHz (cost per sample of the render path; `sizeof(npiq_engine)` = 24 bytes is the first RAM entry).
