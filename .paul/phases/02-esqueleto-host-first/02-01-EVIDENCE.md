# 02-01 Evidence — core/ C99 skeleton, host render, golden

All runs 2026-12-12, WSL2 Ubuntu 24.04, from `make clean`. Nothing touched the FM-1.

## Tools

| Tool | Version |
|---|---|
| gcc | Ubuntu 13.3.0-6ubuntu2~24.04.1 |
| clang (host) | Ubuntu 18.1.3 (1ubuntu1) |
| JieLi clang | 4.0.1, `~/.jieli/toolchain/pi32v2/bin/clang`, sha256 `c45189ee624de0430deb0db02e6dce171fb5538e7fe323e3964dc8ac6236240f` |
| Python | 3.12.3 (`wave`, run with `-I`) |
| make | GNU Make 4.3 |
| fm1-base | submodule at 146c05c (read only: target flags, mul64 pattern) |

## Results by acceptance criterion

| AC | Check | Result |
|---|---|---|
| AC-1 | `make test`: core/ with gcc and clang, `-std=c99 -pedantic -Wall -Wextra -Werror` | 0 warnings, exit 0 |
| AC-1 | `make target`: JieLi clang `-target pi32v2 -mcpu=r3 -mfprev1 -ffp-contract=off -O2 -std=c99 -Wall -Wextra -Werror` | 0 warnings, exit 0 |
| AC-1 | `grep -rhoE '#include <[^>]+>' core/` | only `<stdint.h>` |
| AC-2 | two renders, same seed, bit-identical | pass |
| AC-2 | fixture (10 s, seed 0x6E706971, block 256, master 4096) vs `tests/golden/fixture.sha256` | `d065e8d61708307dcf84e793b7d7e8a0a68a0d2ea2261a789f106142566ef42e`, matched by the in-test hash **and** by `sha256sum` of the renderer's file |
| AC-2 | gcc vs clang | same hash (`gcc and clang agree: d065e8d6…`) |
| AC-2 | seed + 1 | different hash |
| AC-2 | sha256 self-test (FIPS 180-2: "", "abc", 448-bit) | pass |
| AC-2 | `FLT_EVAL_METHOD == 0` | pass |
| AC-2 | `check_wav.py` (Python `wave`) | 2 ch, 24-bit, 44118 Hz, 441180 frames, peak 5 896 977 |
| AC-2 | `make golden` with a golden present, no `GOLDEN_UPDATE=1` | refused, exit 2 |
| AC-2 | `make golden GOLDEN_UPDATE=1` without `REASON` | refused |
| AC-2 | test against a wrong golden hash | `FAIL … golden 0000…`, exit 1 |
| AC-3 | blocks 1, 7, 64, 128, 1000, a mixed cycle (1, 300, 7, 512, 3, 256, 129), random 1..512 vs block 256 | all bit-identical |
| AC-3 | a click starts mid-block for each size | pass for all except block 1, where every frame is a block start (vacuous) |
| AC-3 | renderer CLI `--block 1/7/1000` and `--random-blocks` vs `--block 256` (`cmp`) | identical, gcc and clang |
| AC-3 | timing | countdown `samples_to_next`; no absolute sample counter |
| AC-4 | `tests/check_core_symbols.sh` on host objects (gcc, clang) and target objects (JieLi nm) | `core symbols ok (4 objects …)` ×3 |
| AC-4 | checker catches violations (mutation) | host object with `malloc` + `int g` → both flagged; target object with `double` and `sinf` → `__muldf3`, `sinf` flagged |
| AC-4 | `make sanitize`: ASan + UBSan + float-cast-overflow, `-fno-sanitize-recover=all`, gcc and clang | 61 checks, 0 failed, both |
| AC-4 | RT review | below: 0 S1, 0 S2, 3 S3 → approved with S3 |
| AC-5 | master 0 → silence (4 s render) | pass |
| AC-5 | master 4096 = unity (`npiq_out_gain == 1.0f`; 1.0 → 8 388 607; 0.5 → 4 194 304) | pass |
| AC-5 | master 4097, 50000, 0xFFFFFFFF → as 4096 | pass |
| AC-5 | ±2.0, ±1e30, FLT_MAX, ±Inf → ±8 388 607; NaN → 0; Inf × master 0 → 0 | pass (and no float-cast-overflow report under the sanitizer) |
| AC-5 | n = 0: buffer untouched, state unchanged, what follows unchanged | pass |
| AC-5 | denormals: 10 s, every tick, envelope 0 or ≥ 1e-6, no subnormal or non-finite output | pass |

`sizeof(npiq_engine)`: **24 bytes**, on host (test print) and target (`nm -S` of `tests/sizeof_engine.c`).

## mul64 (target disassembly)

`objdump -d -mcpu=r3` over the four target objects, pattern `rN_rM [+-]?= rA * rB` (fm1-base `mul64_near_loads`):

```
build/target/core/util/fixed.o
npiq_mul_u32_u32:
       0:    f8 e1 10 00       	r1_r0 = r1 * r0 (u)
       4:    80 00             	rts
```

That is the only 64-bit multiply, inside the `noinline` helper, with no load before or after it.
`NPIQ_PHASE_INC_CONST(220)` folds to 21 417 570 at compile time. One 32-bit division (`r3 = r1 / r2 (u)`)
sits in `npiq_probe_init`, outside the render path. The full ELF-level check runs in 02-04.

## RT review (/rt-safety-reviewer) — entry `npiq_render`, called from fm1-base `app_render` (audio interrupt)

**Call graph:** `npiq_render` → `npiq_out_gain`, `npiq_probe_tick` (→ `probe_sin_pi`, `npiq_rng_next`/`_unit`/`_bipolar`, inline), `npiq_out_sample`.
No other external symbol in the target objects (nm: only the U references between core/'s own files). **Black boxes: none.**

**Section A (forbidden):** no allocation, lock, wait, I/O, syscall or libm, checked by symbol on host and target. No recursion, no VLA.

**Section B (contracts):** `n = 0` writes nothing (tested); any block size gives the same output (tested).
`master_q12` is read once per call. Out of range counts as 4096.

**Section C (communication):** nothing shared. `master_q12` arrives by value; the engine is owned by the caller and touched only by the render. Parameter delivery arrives in phase 3.

**Section D (numerical):** NaN and Inf are handled in the output stage before the conversion. Denormals: the envelope is floored at 1e-6, and the tone is a bounded polynomial. There is no memset and no large reset in the callback.

```
RT-01 [S3] core/engine.c:13 — npiq_render does not check lr == NULL with n > 0
  Rule: 20 §B (null buffers). Contract: fm1-base always passes its DMA half buffer (plat.h app_render).
  Fix: none in the audio path (one branch per call would hide a platform bug). Documented as the caller's duty in npiq.h.
RT-02 [S3] core/engine.c:16-19 — three out-of-line calls per frame across translation units (no LTO)
  Rule: 20 §D (hot path cost). Not a safety issue; cost to be measured in 02-02 (360 MHz budget).
  Fix: if 02-02 shows it matters, make probe_tick/out_sample static inline in their headers.
RT-03 [S3] core/voice/probe.c:46 — denormal protection relies on a floor, not FTZ
  Rule: 20 §D (FTZ/DAZ). pi32v2 FTZ behaviour is unverified (deferred issue, SPECIAL-FLOWS).
  Fix: keep the floor rule for every decaying state (docs/CORE.md rule 5); verify FTZ on the device after M0.
```

Count: S1 0, S2 0, S3 3. **Verdict: approved with S3.**

## Deviations

| # | What | Why |
|---|---|---|
| D1 | The first golden (`31a88f45…`) was discarded before any commit, and the click level was lowered from 0.3–1.0 to 0.2–0.6 | Its peak hit 8 388 607: the fixture clipped and was sitting on the clamp. The golden history starts at the corrected fixture (`d065e8d6…`) |
| D2 | Files added beyond `files_modified`: `core/util/fixed.c` (the `noinline` helper needs a separate translation unit), `tests/sizeof_engine.c` (target `sizeof`) | Needed by Task 1 and the audit's sizeof item |
| D3 | `NPIQ_MASTER_UNITY` sits in `core/npiq.h` (public), not `core/mix/out.h` | The host renderer needs it without including core/'s internals |
| D4 | The target build adds `-Wextra` to the plan's flags | Stricter, not looser; zero warnings |
