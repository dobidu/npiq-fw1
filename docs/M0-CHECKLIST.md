# M0 checklist

The M0 gate allows writing to the FM-1 for the first time. Its criteria come from
`.paul/ROADMAP.md` (Gates › M0). Each criterion below has a state, the evidence for
it, and who closes it. **No criterion is marked `met` without evidence. Only Carlos
opens the gate.**

States: `met` · `pending` · `accepted as deferred` (needs Carlos's explicit OK).

Last updated: 2026-12-12 (plan 01-03, host part).

| # | Criterion (ROADMAP M0) | State | Evidence | Owner |
|---|---|---|---|---|
| 1 | Base chosen and justified | met | `docs/PLATFORM.md`; `.paul/phases/01-reconhecimento-e-seguranca/CONTEXT.md`; fm1-base pinned `146c05cb…` (`.gitmodules`) | Claude, approved by Carlos in /paul:discuss 1 |
| 2 | Toolchain on WSL2 | met | `01-01-EVIDENCE.md`: toolchain sha256 matches lock; host + target builds exit 0; `hello.fwsc` `de23ce90…09c`; mul64 check "none" | Claude |
| 3 | HANDOFF §3 without [VERIFICAR] | pending | Two items left: the hole between ENV and LFO (HANDOFF.md line 70; Carlos checks with a torch, 01-03) and the clock effect on the mul64 CPU fault (line 77; can only be measured on the device after M0 → proposed **accepted as deferred** to phase 2, CONTEXT.md question 1) | Carlos |
| 4 | Flash and screen variants of the unit identified | met | Unbricker `info`, 2026-12-12: flash `0xB36014`, new screen (ROADMAP phase 1 scope; HANDOFF v0.9 §3) | Carlos |
| 5 | Full factory dump stored in two places and verified | pending | 01-02 checkpoint: `backup_unit.py backup` final `Backup OK` block (sha256, flash ID, chip key, both copies re-read) → `01-02-EVIDENCE.md` AC-6 | Carlos |
| 6 | Official V15 package stored | met | Vendor serves V16 only; genuine V15 recovered from the Internet Archive (2026-10-09 capture), sha256 `db1642b2…`; `backup_unit.py package` exit 0, firmware region `6edf3c37…` = official V15. Stored in `~/npiq-private/FM-1.fwsc` (WSL) and `C:\Users\carlo\npiq-private\FM-1.fwsc`; V16 (`d017fb65…`) kept beside it as `FM-1_V16.fwsc` → `01-02-EVIDENCE.md` | Claude |
| 7 | Restore route through the Unbricker ready | pending | Ready on the host: Unbricker pinned `331f848c…`, `fm1_unbrick.py` sha256 `263df427…`, `docs/RECOVERY.md`. `fm1_unbrick.py setup` done on Carlos's Windows PC (loader `d41da612…` OK, `backup_unit.py check` exit 0). Unit is **V15** (`FM-1_015`), so the route is `restore --verify-v15`, firmware region only (`01-02-EVIDENCE.md`). Still needed: the dump (#5) | Carlos |
| 8 | Hardware key (Pico + FM-1 Transporter) tested read-only | pending | Host part done: official UF2 `91822ed2…7a0f890` matches release `v0.1.0` = pinned commit `14fd4dfe…`; wiring and commands in `docs/RECOVERY.md` › Hardware key. Needs Carlos's `info` + `dump` and a `compare` with factory regions identical → `01-03-EVIDENCE.md` AC-3 | Carlos |
| 9 | AC-01 preconditions met | pending | AC-01 (ACCEPTANCE.md): verified full dump (#5), hardware key tested read-only (#8), restore by the Unbricker (#7) | follows #5, #7, #8 |

## Before opening: what the first write will do

These are not criteria, but Carlos should know them before deciding.

- **Settings area `0xFC000`.** The fm1-base template stores app settings at
  `0xFC000`, `0xDC000`, `0xDE000`. `0xFC000` is the factory firmware's settings area,
  so the first install overwrites the factory settings there. The dump (#5) covers it.
  To be settled in phase 2 (`.paul/phases/02-esqueleto-host-first/research/plataforma-host.md`).
- **V15, not V16.** Carlos's unit runs V15, so going back to the official firmware
  never writes the boot head. (On a V16 unit it would need `full-restore`.)
- **What act opens M0** is still open (CONTEXT.md question 2). Proposed: the AC-01
  round trip (install `app/hello`, then return to the official firmware), done once,
  with Carlos present.

## Decision

| Date | Decision | By | Reason |
|---|---|---|---|
| — | not yet decided | Carlos | — |
