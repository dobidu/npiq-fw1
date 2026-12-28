# M0 checklist

The M0 gate allows writing to the FM-1 for the first time. Its criteria come from
`.paul/ROADMAP.md` (Gates › M0). Each criterion below has a state, the evidence for
it, and who closes it. **No criterion is marked `met` without evidence. Only Carlos
opens the gate.**

States: `met` · `pending` · `accepted as deferred` (needs Carlos's explicit OK).

Last updated: 2026-12-28 (M0 opened by Carlos without #8; AC-01 proven on the unit, plan 07-08).

**Gate state: OPEN since 2026-12-28.** Carlos's decision (table below). Row #8 is still untested; the way back
proven on the unit is the Unbricker's `full-restore` from the own dump (`docs/M0-ROUNDTRIP.md`).

| # | Criterion (ROADMAP M0) | State | Evidence | Owner |
|---|---|---|---|---|
| 1 | Base chosen and justified | met | `docs/PLATFORM.md`; `.paul/phases/01-reconhecimento-e-seguranca/CONTEXT.md`; fm1-base pinned `146c05cb…` (`.gitmodules`) | Claude, approved by Carlos in /paul:discuss 1 |
| 2 | Toolchain on WSL2 | met | `01-01-EVIDENCE.md`: toolchain sha256 matches lock; host + target builds exit 0; `hello.fwsc` `de23ce90…09c`; mul64 check "none" | Claude |
| 3 | HANDOFF §3 without [VERIFICAR] | met (one item accepted as deferred) | Hole between ENV and LFO: Carlos looked with a torch, nothing visible, manual mentions no microphone → [FATO] (2026-12-12). Clock effect on the mul64 fault: **accepted as deferred** to phase 2 by Carlos (2026-12-12, CONTEXT.md Q1); the noinline-helper rule (§4.11) applies meanwhile | Carlos |
| 4 | Flash and screen variants of the unit identified | met | Unbricker `info`, 2026-12-12: flash `0xB36014`, new screen (ROADMAP phase 1 scope; HANDOFF v0.9 §3) | Carlos |
| 5 | Full factory dump stored in two places and verified | met | 2026-12-12 13:57: `Backup OK`, sha256 `c8d3d829…`, both reads identical, flash `0xB36014`, chip key `0x980F`; copies on two internal disks, both re-checked with `sha256sum -c` → `01-02-EVIDENCE.md` AC-6 | Carlos |
| 6 | Official V15 package stored | met | Vendor serves V16 only; genuine V15 recovered from the Internet Archive (2026-10-09 capture), sha256 `db1642b2…`; `backup_unit.py package` exit 0, firmware region `6edf3c37…` = official V15. Stored in `~/npiq-private/FM-1.fwsc` (WSL) and `$HOME\npiq-private\FM-1.fwsc`; V16 (`d017fb65…`) kept beside it as `FM-1_V16.fwsc` → `01-02-EVIDENCE.md` | Claude |
| 7 | Restore route through the Unbricker ready | met | Ready on the host: Unbricker pinned `331f848c…`, `fm1_unbrick.py` sha256 `263df427…`, `docs/RECOVERY.md`. `fm1_unbrick.py setup` done on Carlos's Windows PC (loader `d41da612…` OK, `backup_unit.py check` exit 0). Unit is **V15** (`FM-1_015`). Dump (#5) is clean for `repair-settings --factory`. Route chosen by Carlos (2026-12-12, CONTEXT.md Q3): `full-restore --image <own dump>`, rehearsed in mock over a simulated install: head unchanged, 152 sectors, read-back = dump byte for byte (`01-02-EVIDENCE.md`, deviation D-01-02-1). Fallback: `restore --verify-v15` + `repair-settings` | Carlos |
| 8 | Hardware key (Pico + FM-1 Transporter) tested read-only | pending | Host part done: official UF2 `91822ed2…7a0f890` matches release `v0.1.0` = pinned commit `14fd4dfe…`; wiring and commands in `docs/RECOVERY.md` › Hardware key. Needs Carlos's `info` + `dump` and a `compare` with factory regions identical → `01-03-EVIDENCE.md` AC-3 | Carlos |
| 9 | AC-01 preconditions met | met, except #8 (opened without it by Carlos's decision) | 2026-12-28, ROUNDTRIP step 1: fresh cable backup, two reads identical, sha256 `c8d3d829…` = factory dump, `backup_unit.py compare`: every region `same`, `RESULT: consistent`. Restore by the Unbricker then proven with a write (AC-01 PASS, `.paul/phases/07-persistencia-midi-e-acabamento/07-08-EVIDENCE.md`) | Carlos |

## Before opening: what the first write will do

These are not criteria, but Carlos should know them before deciding.

- **Where the first install writes data.** The fm1-base template stores app objects at
  `0xFC000` (settings), `0xDC000`, `0xDE000`, and its updater uses `0xE0000`–`0xE4FFF`.
  `0xFC000`–`0xFEFFF` is erased at the factory (Felucca-family globals), so nothing factory
  is lost there. The other addresses lie in stock V15's own settings store (`0x93000`–`0xE8FFF`):
  after going back to V15, it would read those leftovers as its settings.
- **Going back: own dump first.** The unit's factory firmware (`8c1d13a5…`, same as another
  `0xB36014` unit in upstream issue #15) differs from the public V15 package in all 143
  sectors. `full-restore --image <own dump>` puts back the exact factory bytes, settings
  areas included, keeps Bluetooth data and `key_mac`, and leaves the head alone because it
  already matches (run with `--plan-only` first: it must say `head unchanged`). Fallback:
  `restore --verify-v15` **plus** `repair-settings --factory <own dump>` (working V15, not
  the factory bytes).
- **V15, not V16.** Carlos's unit runs V15, so going back to the official firmware
  never writes the boot head. (On a V16 unit it would need `full-restore`.)
- **What act opens M0** (decided by Carlos, 2026-12-12, CONTEXT.md Q2): the AC-01 round
  trip, once, with Carlos present: install `app/hello`, check it boots, return with
  `full-restore --image <own dump>` (after `--plan-only` shows `head unchanged`), check V15. Step by step: `docs/M0-ROUNDTRIP.md`.

## Hints, not criteria

Things seen off the device that make a first install less blind. None of them is an acceptance criterion,
none opens M0, none replaces a check above.

- fm1-emu (plan 04-05, docs/EMULATOR.md): npiq.fwsc boots in the emulator, its STAGE is pixel-identical to
  ui_render's before PLAY, and 10 s after PLAY is the host render (correlation 1.0000, within 1 LSB after the
  master gain). Says nothing about cycles, cache, flash timing or the real panel. Evidence:
  `.paul/phases/04-fm-cloud-e-desvio-de-tom/04-05-EVIDENCE.md`

## Decision

| Date | Decision | By | Reason |
|---|---|---|---|
| 2026-12-12 | **Hold.** 01-03 closed with #8 and #9 pending. Rule change: Carlos may later open M0 without #8 (hardware key tested), taking the risk himself; that is a separate, explicit decision | Carlos | Pico and adapter not yet here; phase 2 is host-only and needs no device |
| 2026-12-28 | **Open, without #8.** Asked: open M0 now, without the Pico key tested (#8), taking the risk? Answer: "sim". Every WRITE still needs Carlos's confirmation, one step at a time. Same day: AC-01 round trip PASS, then npiq (07-07 build) installed | Carlos | The MVP is ready on the host; the Unbricker route was ready (#7) and was then proven with a write |
