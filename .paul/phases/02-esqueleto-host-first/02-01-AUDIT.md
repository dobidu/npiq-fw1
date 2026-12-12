# Enterprise Plan Audit Report

**Plan:** .paul/phases/02-esqueleto-host-first/02-01-PLAN.md
**Audited:** 2026-12-12
**Verdict:** conditionally acceptable → ready after the upgrades below

---

## 1. Executive Verdict

Conditionally acceptable. The layering is right: `core/` is pure, mechanically checked, and uses the
platform's own render signature. As written, though, the golden file could be regenerated silently,
which would make AC-02 prove nothing. The output stage had undefined behaviour on out-of-range floats,
and event timing was left ambiguous. With the applied upgrades I would approve it.

## 2. What Is Solid

- The render signature mirrors `app_render` (plat.h), so 02-04's adapter is a pass-through and no
  semantics change at integration.
- The audio-thread rules are checked by symbol (`nm`), not by review alone. The check is cheap,
  objective and repeatable, and it runs on both host and target objects.
- The core is compiled with the real target compiler (JieLi clang 4.0.1, the platform's own flags)
  from the first plan, so C99 features the old compiler rejects surface now, not in 02-04.
- Block independence is tested bit-exact against several sizes, plus a random sequence, with events
  forced into mid-block positions.
- Scope is tight: no sequencer, no platform, no device, no dependencies.

## 3. Enterprise Gaps Identified

1. **Golden self-confirmation.** `make golden` could overwrite the reference, and nothing records
   when or why. AC-02 then degrades to "matches whatever was last generated".
2. **Cross-compiler drift unaddressed.** The golden hash would come from one host compiler, while
   `make test` runs two. Either the clang run fails unexplained, or the plan tolerates drift
   implicitly.
3. **UB in the output stage.** A float→int32 conversion of NaN or of an out-of-range value is
   undefined in C. The plan said "clamp" but not where: it must happen in float, before the cast.
   This is audio-thread UB.
4. **Event-timing ambiguity.** The plan said "64-bit counter … or 32-bit with wrap treated". A 32-bit
   absolute counter wraps after ~27 h, and 64-bit arithmetic on this CPU touches the mul64 hazard
   area. The plan left the choice open.
5. **Denormals.** Decaying float envelopes go denormal. That is slow on x86, and the pi32v2 FTZ
   behaviour is unverified (deferred issue). Host and target behaviour could diverge.
6. **Unverified tooling.** The hand-written sha256 and WAV writer had no independent check. A buggy
   hash makes every golden meaningless; a malformed WAV goes unnoticed until someone listens.
7. **`master_q12` range.** Undefined above 4096. The template reads it once per block (constant per
   call), which matters for block independence once the master moves.
8. **Mixed build artefacts.** Two host compilers writing to one build directory can link stale
   objects.
9. **Evidence gaps.** Compiler versions and `sizeof(npiq_engine)` (a RAM-budget input for 02-02)
   were not required in the evidence.

## 4. Upgrades Applied to Plan

### Must-Have (Release-Blocking)

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | Golden self-confirmation | AC-2, Task 2, verification | `make test` never regenerates; `make golden` refuses without `GOLDEN_UPDATE=1`; every regeneration is logged in `tests/golden/README.md` (old → new hash, compiler, reason) |
| 2 | Cross-compiler drift | AC-2, Task 2, verification | gcc and clang must give the same sha256; `FLT_EVAL_METHOD == 0` checked in tests; a mismatch is a failure, not a new golden |
| 3 | UB in output stage | AC-5, Task 1 | NaN → 0, clamp in float before the cast, `-fsanitize=float-cast-overflow` test with forced inputs |
| 4 | Event-timing ambiguity | AC-3, Task 1 | Countdown to the next event; no absolute sample counter |

### Strongly Recommended

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | Denormals | AC-5, Task 1 | Envelopes zeroed below 1e-6f |
| 2 | sha256 / WAV unverified | AC-2, Task 2, verification | FIPS 180-2 vectors before use; `tests/check_wav.py` reads the WAV with Python's `wave` |
| 3 | `master_q12` range | AC-5, Task 1 | Saturate at 4096; gain constant per call; documented in `docs/CORE.md` |
| 4 | Mixed build artefacts | Task 2 | `build/gcc`, `build/clang`, `build/target` |
| 5 | Evidence gaps | Task 3 | Exact compiler versions and clang sha256; `sizeof(npiq_engine)` on host and target |

### Deferred (Can Safely Defer)

| # | Finding | Rationale for Deferral |
|---|---------|----------------------|
| 1 | CI (GitHub Actions) running `make test target` | The private repo has one developer; `make test` is one command. SPECIAL-FLOWS lists CI for the harness, so it belongs in a later phase-2 plan once the app build (02-04) exists |
| 2 | Host-vs-target golden tolerance | Needs the device (M0); the plan already says it is defined at measurement time |
| 3 | Cost per sample | Plan 02-02 |
| 4 | Fuzzing `npiq_render` with random `n` and `master` | Partly covered by the random block test; full fuzzing adds little at this size |

## 5. Audit & Compliance Readiness

- **Evidence:** EVIDENCE.md with commands, outputs, hashes and compiler versions; the golden history
  sits in the repo next to the golden itself.
- **Silent failures:** golden drift, UB and allocation each have a mechanical check now. No step
  relies on listening.
- **Reconstruction:** the seed, compiler versions and hashes recorded are enough to reproduce any
  golden.
- **Ownership:** Claude executes; Carlos approves the plan. A golden change needs an explicit flag
  and a written reason.

## 6. Final Release Bar

- **Must be true:** `make test` green on gcc and clang with one shared hash; `make target` warning-free;
  the symbol checks pass on host and target; the RT review has no high finding; the golden is
  protected.
- **Remaining risks:** host bit-exactness says nothing about the target's float behaviour (FTZ,
  rounding) until M0; the mul64 hazard is only scanned at object level until 02-04.
- **Sign-off:** I would sign with the upgrades applied.

---

**Summary:** Applied 4 must-have + 5 strongly-recommended upgrades. Deferred 4 items.
**Plan status:** Updated and ready for APPLY

---
*Audit performed by PAUL Enterprise Audit Workflow*
*Audit template version: 1.0*
