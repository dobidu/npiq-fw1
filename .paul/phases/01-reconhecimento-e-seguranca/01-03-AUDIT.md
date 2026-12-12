# Enterprise Plan Audit Report

**Plan:** .paul/phases/01-reconhecimento-e-seguranca/01-03-PLAN.md
**Audited:** 2026-12-12 (autonomous session)
**Verdict:** conditionally acceptable → acceptable with the upgrades below (applied)

## 1. Executive Verdict
Acceptable once three gaps are closed:
- the region comparison did not require the unit's factory data to match, and factory data is the region most likely to reveal a bad read;
- the loader binary sent by fm1t.py was not verified;
- Pico support upstream is "untested", and the plan had no stop rule for an abnormal `info`.

## 2. What Is Solid
- Two independent read paths (cable, hardware key) compared region by region.
- The gate decision is a `checkpoint:decision` owned by Carlos; Claude cannot mark M0 open.
- `sudo` is avoided; a missing ARM toolchain becomes a recorded pending item, not a silent install.

## 3–4. Gaps and Upgrades
| # | Class | Finding | Change |
|---|---|---|---|
| 1 | Must-have | Factory regions not required identical | AC-3: 0xE9000–0xE9FFF and 0xFF000–0xFFFFF must match |
| 2 | Must-have | Loader not verified | Task 1 + runbook: wl82loader.bin sha256 `d41da612…` |
| 3 | Must-have | Untested Pico path, no stop rule | Checkpoint: stop on failed `info` or wrong key; no `dump` |
| 4 | Strongly rec. | Self-built vs released UF2 | Prefer the official release with its hash; record which one was used |

Deferred:
- Pico 2 W evaluation (only relevant if the RP2040 Pico misbehaves).
- An upstream PR adding 0xB36014 to the Transporter (would make the Pico a write path; post-M0 topic).

## 5–6. Readiness and Release Bar
Evidence is per region, by hash. Ownership is explicit: Claude prepares, Carlos acts and decides. Remaining risk: untested Pico firmware on the USB bus of an FM-1 in ROM mode. It is read-only, a power cycle clears it, and the stop rule covers it.

**Summary:** 3 must-have + 1 strongly-recommended applied; 2 deferred.
