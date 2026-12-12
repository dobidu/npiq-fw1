# core/ — contract and rules

`core/` is npiq FW-1's sound engine: sequencer, voices and effects, in pure C99. It builds unchanged
for the host (tests, WAV renders), and for the FM-1 (JieLi clang 4.0.1, through fm1-base). It knows
nothing about the platform. The platform calls it.

## Render contract

```c
#include "core/npiq.h"

static npiq_engine eng;                 /* static memory: core/ never allocates */
npiq_init(&eng, seed);
npiq_render(&eng, lr, n, master_q12);   /* from fm1-base's app_render, in the audio interrupt */
```

| Item | Value |
|---|---|
| Frames | `n` stereo frames, interleaved L, R; any `n` ≥ 0 (`n = 0` writes nothing) |
| Sample format | `int32_t`, 24-bit full scale: −8 388 607 … +8 388 607 (fm1-base `app_render`) |
| Sample rate | 24 MHz / 544 = 44 117.647 Hz (`NPIQ_FS_NUM / NPIQ_FS_DEN`); WAV headers say 44 118 |
| Block size | the platform's is 256 frames (≈ 5.8 ms). The output never depends on how a render is split into calls (AC-03) |
| `master_q12` | 0 … 4096, 4096 = unity; higher values count as 4096. Read once per call, so the gain is constant within a call, as in fm1-base's template |
| Seed | same seed → same output, bit for bit, on the same binary (AC-02) |

Internally everything is float, full scale ±1.0. The output stage (`core/mix/out.c`) maps NaN to 0
and clamps in float before converting, since a float → int conversion out of range is undefined in C.
It rounds half away from zero and clamps again as an integer.

## Rules for every file in core/

1. **C99 only.** The only headers allowed are `<stdint.h>`, `<stddef.h>` and `<stdbool.h>`, plus
   core/'s own. No SDK header, no fm1-base header, nothing from `platform/`.
2. **Nothing that can block or allocate on the audio path.** No `malloc`/`free`, no I/O
   (`printf`, files), no locks, no libm (`sinf`, `expf` …: cost on the target, and results that
   differ between C libraries). `tests/check_core_symbols.sh` enforces this on the object files, for
   host and target.
3. **No mutable globals.** All state lives in `npiq_engine`, which the caller owns. Only `const`
   tables may be global. The symbol check rejects any `B`/`b`/`D`/`d` symbol.
4. **Single-precision float.** The FPU has no double precision, so `double` would be emulated: don't
   use it. Every float constant gets the `f` suffix. Build with `-ffp-contract=off` (no fused
   multiply-add, the same as fm1-base's target flags), so the host computes the same operations as
   the target.
5. **No denormals.** Anything that decays (envelopes, feedback) is forced to 0 below a floor
   (1e-6 for the probe). Whether the pi32v2 FPU flushes denormals is not yet known.
6. **64-bit multiplies.** The AC791N CPU can corrupt a 32×32→64 multiply inlined near narrow loads
   (HANDOFF §3, fm1-base `bsp/docs/CPU.md`). Any such multiply goes through `npiq_mul_u32_u32`
   (`core/util/fixed.c`, `noinline`). Constants folded at compile time (`NPIQ_PHASE_INC_CONST`) are
   fine. Better still: avoid 64-bit products.
7. **No absolute sample counters for timing.** Count down to the next event instead, so nothing
   wraps in a long session.
8. No VLAs, no recursion. Any `n` works without a scratch buffer.

## Building and testing

| Command | What it does |
|---|---|
| `make test` | Builds core/, the tests and the renderer with gcc **and** clang (`build/gcc`, `build/clang`). Runs the tests, the symbol check and the WAV check. Both compilers must produce the same golden hash |
| `make sanitize` | The tests under AddressSanitizer + UndefinedBehaviorSanitizer (and `float-cast-overflow` with clang) |
| `make target` | core/ with JieLi clang 4.0.1 and fm1-base's target flags (`build/target`), plus the symbol check on those objects |
| `make golden` | Regenerates `tests/golden/`. Refuses to overwrite without `GOLDEN_UPDATE=1`; each regeneration is logged in `tests/golden/README.md` |
| `build/gcc/npiq_render --seed S --seconds T --out F.wav` | Renders the fixture to a 24-bit stereo WAV |

**Golden files are bit-exact on the host only.** gcc and clang on x86-64 agree because the core uses
IEEE-754 single precision, no fused multiply-add and no libm, and `FLT_EVAL_METHOD` is 0 (checked by
the tests). Between host and FM-1 the tolerance is set when the device can be measured (after M0).

## The test probe

`core/voice/probe.c` is a fixture for the tests, not an instrument: a quiet 220 Hz sine plus seeded
noise clicks every ~125 ms. The click times come from a countdown and ignore block boundaries, so
splitting a render differently must not change a single bit. Phase 3 replaces it with the real
sequencer and voices.
