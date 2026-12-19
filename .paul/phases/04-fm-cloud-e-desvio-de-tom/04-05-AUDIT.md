# Enterprise Plan Audit Report

**Plan:** .paul/phases/04-fm-cloud-e-desvio-de-tom/04-05-PLAN.md
**Audited:** 2026-12-19T13:00-03:00
**Verdict:** conditionally acceptable → ready after the upgrades below

---

## 1. Executive Verdict

Conditionally acceptable. The plan's scope is right: a third-party tool outside the repo, no firmware change, no gate,
nothing near the FM-1. The weak points were in supply chain and reproducibility: the pin was by tag (v0.6.0 is a
lightweight tag, it can move), third-party native code was to be built and run with full network and device access,
the "is it a pass" thresholds were not numbers, and a run could not be reconstructed (which package, which binary,
which command). With the upgrades applied I would approve it.

## 2. What Is Solid

- Emulator results are hints only; no AC, golden or budget line depends on them, and M0 is not replaced. This keeps a
  reverse-engineered, unvalidated model out of every decision that matters.
- Review of the source before the first build, outside the repo, not vendored: the same pattern as the Unbricker.
- Our own hello.fwsc as the control, and a stop rule if it does not boot: separates emulator faults from ours.
- No change to core/, app/, platform/, ui/ to suit the emulator; failures go to the checkpoint.
- --usb, the socket remote and firmware downloads are excluded by name.

## 3. Enterprise Gaps Identified

1. Pin by tag: a lightweight tag can be moved upstream; Cargo.lock not fingerprinted.
2. Device reach: Cargo.lock may contain USB/HID/MIDI/serial crates; the plan reviewed flags but not whether those
   crates are reached on the default path. With the FM-1 possibly attached, that is the one route to the device.
3. Network: build.rs and the emulator ran with network; "offline" was a cargo flag, not an enforced isolation.
4. Reproducibility: no record of git HEAD, package sha256, binary sha256, command, env per run; the .fwsc files on disk
   might be stale.
5. Thresholds for blank/silent/no-boot and the exit codes were words, not numbers; easy to tune after seeing results.
6. Screen compare: ref_demo.png is the static STAGE, the playing STAGE has live dots; size/orientation/byte order
   (lcd_blit swaps bytes) could make the diff meaningless or crash the checker.
7. Audio: sample rate of the recording assumed; correlation against a 44 117.647 Hz render could be wrong silently.
8. Key script: no fallback if PLAY cannot be pressed.
9. make emu-smoke could be read as allowed to fetch/build (network from make).

## 4. Upgrades Applied to Plan

### Must-Have (Release-Blocking)

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | Pin by tag | AC-1, Task 1 | Pin by sha 6aa02258…; refuse other HEAD; Cargo.lock sha256 recorded |
| 2 | Device reach | AC-1, Task 1 | Device/network crates in Cargo.lock listed; shown reached only behind unused flags, else stop |
| 3 | Network | AC-1, Task 1/2, boundaries, verification | Build and runs under `unshare -rn` (checked available); network only for clone + cargo fetch |

### Strongly Recommended

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | Reproducibility | AC-2, Task 2, verification | Rebuild both .fwsc from HEAD; run.txt per run (HEAD, sha256s, command, env, timeout) into EVIDENCE |
| 2 | Thresholds | AC-4, Task 2, verification | Blank < 2 colours or < 1 % off background; silent < −60 dBFS; exit codes 0/1/2/3; fixed before first npiq run |
| 3 | Screen compare | AC-3, Task 2 | Frame before PLAY diffed vs ref_demo; playing frame checked for dots only; mismatches reported, not crash |
| 4 | Audio rate | AC-3 | Rate/format read from recording; resample host render for correlation only |
| 5 | Key fallback | AC-3 | No PLAY / no start = finding; audio still recorded |
| 6 | make and network | AC-4, boundaries | emu-smoke never fetches/builds; prints sha256s it ran |

### Deferred (Can Safely Defer)

| # | Finding | Rationale for Deferral |
|---|---------|----------------------|
| 1 | Licence scan of fm1-emu's dependencies | Not distributed, not linked; only fm1-emu's own MIT licence is recorded |
| 2 | Emulator fidelity (cycles, cache, XIP) | Out of scope by design: numbers are hints, M0 calibration is the source |
| 3 | Running emu-smoke in CI | No CI yet (deferred since 02-01); decided at the checkpoint |

## 5. Audit & Compliance Readiness

With the upgrades: each run is reconstructible from run.txt (HEAD, package and binary hashes, command); the pin is
immutable; the source review precedes execution and is written with file:line; thresholds are fixed before results;
nothing silently passes (missing tool = exit 2, timeout = exit 3). Ownership: decisions on keeping emu-smoke and on
any upstream report stay with Carlos at the checkpoint.

## 6. Final Release Bar

Before it ships: pin by sha, device crates reviewed, isolated build and runs, thresholds fixed, run records in
EVIDENCE, make test/target/cost unchanged, core/ app/ platform/ ui/ untouched. Remaining risk: the emulator may be
wrong in ways we cannot see (timing, peripherals); that is accepted because nothing depends on it. I would sign this
with the upgrades applied.

---

**Summary:** Applied 3 must-have + 6 strongly-recommended upgrades. Deferred 3 items.
**Plan status:** Updated and ready for APPLY

---
*Audit performed by PAUL Enterprise Audit Workflow*
*Audit template version: 1.0*
