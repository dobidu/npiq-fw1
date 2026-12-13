# core/ — contract and rules

`core/` is npiq FW-1's sound engine: sequencer, voices and effects, in pure C99. It builds unchanged
for the host (tests, WAV renders), and for the FM-1 (JieLi clang 4.0.1, through fm1-base). It knows
nothing about the platform. The platform calls it.

## Render contract

```c
#include "core/npiq.h"

static npiq_engine eng;                 /* static memory: core/ never allocates */
npiq_init_instrument(&eng, seed, bpm100, &pattern);   /* or npiq_init(&eng, seed): the test probe */
npiq_render(&eng, lr, n, master_q12);   /* from fm1-base's app_render, in the audio interrupt */
```

Two modes. **Instrument** (`npiq_init_instrument`, plan 03-03): the sequencer plays the pattern and the KIT sounds
it. **Probe** (`npiq_init`): the 02-01 test signal, kept for the core golden. Init runs before the render can (never
under it: it zeroes the engine).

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

## Instrument mode: one render call

1. **Handover** (once a call): a published pattern becomes the live one (below).
2. **Transport** (once a call): `play_req` is a level. Start: every TRACK at step 0, loop 0, the KIT's noise
   reseeded (a start sounds the same every time). Stop: nothing more is emitted; queued hits and RICOCHET balls
   are dropped, sounding voices ring out; playheads `NPIQ_PLAYHEAD_NONE`.
3. **Panic** (once a call): every KIT sound fades out over 32 samples (`npiq_panic`, below).
4. **Chunks** of at most 256 frames (`NPIQ_ENGINE_CHUNK`): the sequencer's events for the chunk; the KIT's
   events sorted by voice (a stable counting sort: same-sample ties keep the sequencer's order); then each voice in
   instrument order renders up to each of its own hits, is hit, goes on (the open hat also stops where a closed hat
   chokes it); the output stage puts the chunk out and zeroes the mix. Voice by voice in instrument order, each
   frame gets its voices added in the same order as one frame at a time, so the sound is the same bit for bit.
   The result is the same, bit for bit, in every block size (`tests/test_engine.c`).

**Event bound.** At most 2 steps a TRACK fall in a chunk (the shortest step, 1/32 at 300 BPM, is 1 103 samples:
static assert), so 2 × (8 KIT instruments + 3 other TRACKS) + 11 voices × 3 bounces = **55**
(`NPIQ_ENGINE_EV_MAX`), of which **40** on the KIT (`NPIQ_ENGINE_KIT_EV_MAX`) and **5** on one voice
(`NPIQ_ENGINE_VOICE_EV_MAX`). The worst-case pattern (300 BPM,
1/32, every instrument, RICOCHET on every step, JITTER 100 %) drops nothing; the most seen in a chunk is 11.

**Words the UI reads** (each written by the render only, one aligned word): `ack`, `live`, `playing`,
`playhead[4]`, `events`, `kit_hits`, `kit_dev`, `inst_dev[8]`.

## Pattern handover (RT-01)

Two `npiq_pattern` buffers. The render reads `pat[live]` only; the UI writes only the other one. No lock, no copy
on the audio path.

| UI state | `npiq_edit_begin` | Leaves by |
|---|---|---|
| EDITABLE | the writable pattern | `npiq_edit_publish`: `published++` → PENDING |
| PENDING (published, not taken) | NULL | the render takes it → STALE |
| STALE (`ack == published`) | NULL | `npiq_edit_sync`: copies the now-live pattern into the writable one → EDITABLE |

The render, at a call's start: if `published != ack`, it flips `live`, points the sequencer and the KIT at the new
pattern, then writes `ack`. `npiq_edit_view` gives the UI the newest pattern in any state (it re-reads `ack` until
it is steady, since the swap can land between its reads). The app keeps the controls' turns that arrive while a
publish is pending and applies them at the next `npiq_edit_begin`, so no detent is lost.

**Why this is enough on the FM-1.** One core; the render runs in the audio interrupt, the UI in the main loop, so
the render runs to completion between two UI instructions and never the other way round. Every shared word is
`volatile`, a single aligned 32-bit access, and has one writer. `NPIQ_BARRIER()` (a compiler memory barrier)
keeps the pattern's stores before `published++`, and the swap before `ack`. No CPU barrier is needed on one core.

**What a swap changes.** Hits already queued keep their time, velocity and flags. A RICOCHET ball's shape is read
when it is thrown; the KIT's settings at each hit; a sounding voice keeps its own. A shorter length wraps a
playhead past the end to 0; a new divisor applies from the next step; DRAG is held to ±half a step.

## Panic

The platform calls `app_panic` from the main loop while the render may still run (fm1-base stops the audio
after it). `npiq_panic` lowers the transport and asks the render for silence; the render, at its next call, fades
every KIT sound over 32 samples (as the hat's choke). Nothing else changes. Re-initialising there instead would
let the interrupt render a half-zeroed engine (RT review, 03-03).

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
splitting a render differently must not change a single bit. Probe mode keeps it for the core golden; the app
plays in instrument mode (03-03). `npiq_render --instrument` renders the demo beat in instrument mode.
