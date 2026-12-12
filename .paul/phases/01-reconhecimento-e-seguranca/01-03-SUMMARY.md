---
phase: 01-reconhecimento-e-seguranca
plan: 03
subsystem: recovery
tags: [rp2040, pico, fm1-transporter, m0-gate, recovery]
requires:
  - phase: 01-reconhecimento-e-seguranca (01-02)
    provides: verified cable dump c8d3d829, backup_unit.py compare
provides:
  - hardware-key runbook (docs/RECOVERY.md › Hardware key) and one-click pico_readonly.ps1
  - docs/M0-CHECKLIST.md (7 of 9 met; #8, #9 pending)
  - docs/M0-ROUNDTRIP.md [M0] (the M0 opening act, on paper)
  - M0 decision: held (Carlos)
affects: [M0 gate, phase 2, AC-01]
key-files:
  created: [docs/M0-CHECKLIST.md, docs/M0-ROUNDTRIP.md, tools/recovery/pico_readonly.ps1, .paul/phases/01-reconhecimento-e-seguranca/01-03-EVIDENCE.md]
  modified: [docs/RECOVERY.md, LICENSES/README.md, HANDOFF.md (§3, §12), ACCEPTANCE.md (AC-01)]
key-decisions:
  - "M0 held; Carlos may later open it without the Pico tested, taking the risk himself"
  - "Official Transporter UF2 v0.1.0 (hash-checked) instead of a local build"
duration: host part ~2h over 2026-12-12; checkpoint not reached
completed: 2026-12-12T15:30:00-03:00
description: "Hardware-key route prepared and dry-tested on the host (official UF2, wiring, one-click read-only script), M0 checklist and round-trip runbook written; the Pico read test is left pending and M0 stays closed by Carlos's decision"
type: Summary
about: "npiq FW-1"
---

# Phase 1 Plan 03: Chave Pico em leitura + checklist do M0 — Summary

**Everything for the hardware key is ready and checked on the host. The read test itself is pending because the Pico and the USB-C adapter have not arrived. Carlos closed the plan with that test pending and M0 held.**

## Acceptance Criteria Results

| Criterion | Status | Notes |
|---|---|---|
| AC-1: reproducible UF2 | Pass (by deviation D2) | Official release `v0.1.0` = pinned commit `14fd4dfe…`, sha256 `91822ed2…` = published digest. Local build not done (`arm-none-eabi-gcc` needs `sudo`); optional |
| AC-2: safe wiring documented | Pass | `docs/RECOVERY.md` › Hardware key: GP0→D+, GP1→D−, GND, VBUS taped, multimeter, plan-B warning, connection order |
| AC-3: Pico read matches the cable dump | **Deferred** | Pico arrives later, adapter on Monday. Ready: `pico_readonly.ps1` (dry-tested against a fake `fm1t.py`: normal path and the stop rule) |
| AC-4: honest M0 checklist | Pass | 9 rows, each with state, evidence and owner; 7 met (#3 with the mul64 clock effect accepted as deferred), #8 and #9 pending; the decision is Carlos's and is recorded |

Checkpoint "open M0?": **hold** (Carlos, 2026-12-12).

## What Was Built

| File | Purpose |
|---|---|
| `docs/RECOVERY.md` › Hardware key | wiring, allowed commands, stop rule, compare, "never" list, one-click section |
| `tools/recovery/pico_readonly.ps1` | `status` → `info` (IDs must be `980F`/`B36014`) → `dump --compare` → `backup_unit.py compare`; nothing else |
| `docs/M0-CHECKLIST.md` | the gate, criterion by criterion |
| `docs/M0-ROUNDTRIP.md` | [M0] the opening act: fresh backup, install hello, checks, `full-restore --image <own dump>` after `--plan-only`, V15 check |
| Windows kit | `npiq-private\tools\FM-1-transporter` (pinned), `pico\` (UF2, loader), `m0\` (hello.fwsc, installer), `pyserial`, `mido` |

## Deviations

| # | What | Impact |
|---|---|---|
| D1 | Host part ran before 01-02 was unified | Approved by Carlos |
| D2 | Official UF2 instead of a local build | Hash-checked; build optional |
| D3 | Plan closed with AC-3 and the Pico checkpoint pending | Carlos's decision; M0 #8 and #9 stay pending; M0 held |
| D4 | M0 round-trip runbook and kit added (not in the plan) | Paper and staging only; nothing ran against the FM-1 |

## Findings

- A power cut during any firmware write can leave the FM-1 "dark", reachable only by a USB_KEY device (upstream TRANSPORTER-GUIDE: the SPL ignores the loader's flash record on a cold boot). This is what the Pico is for.
- On `0xB36014` no write route through a Transporter has been tested by anyone: `fm1t.py` refuses this flash, and the Unbricker's `fm1_transporter_recover.py` accepts it but was written for the XIAO. Even a working Pico would mean an improvised rescue on this unit.
- The ENV/LFO hole was checked by Carlos (torch): nothing there → HANDOFF §3 [FATO].

## Next Phase Readiness

**Ready:** phase 2 (host-first skeleton) needs no device. Everything that touches the FM-1 stays [M0].

**Open:** the Pico read test (AC-3, M0 #8, #9) whenever the parts arrive; then Carlos decides on M0, with or without the key tested.

---
*Phase: 01-reconhecimento-e-seguranca, Plan: 03*
*Completed: 2026-12-12*
