# Technical documentation

| Document | What |
|---|---|
| [BUILDING.md](BUILDING.md) | toolchain, SDK files, host and target builds |
| [PLATFORM.md](PLATFORM.md) | fm1-base and felucca-bsp: what they give, pinned commits |
| [CORE.md](CORE.md) | `core/`: the render contract and the audio-path rules |
| [BUDGETS.md](BUDGETS.md) | CPU and RAM budgets (the source is `core/budget.h`), the static cycle estimate |
| [FLASH-MAP.md](FLASH-MAP.md) | where npiq stores settings, TUNINGS and projects; what the first install writes |
| [UI.md](UI.md) | `ui/`: bands, LANE geometry, colours, the npiq font, screen checks |
| [SEQ.md](SEQ.md) | `core/clock`, `core/seq`: the exact clock, scheduling, DRAG, JITTER, RICOCHET, polymeter, conditions, locks |
| [KIT.md](KIT.md) | `core/voice/kit`: the 8 synthesized instruments, their ranges, headroom, cost |
| [APP.md](APP.md) | `app/npiq`: core/ and ui/ on fm1-base, RAM code, the band schedule, the simulator |
| [CONTROLS.md](CONTROLS.md) | the panel: what each encoder, button and key does, and what works now |
| [RECOVERY.md](RECOVERY.md) | cable-only backup and recovery of an FM-1 |
| [M0-CHECKLIST.md](M0-CHECKLIST.md) | the gate that allows writing to a device |
| [M0-ROUNDTRIP.md](M0-ROUNDTRIP.md) | the first install and return to factory firmware **[M0]** |

These live elsewhere in the repository:

| Document | What |
|---|---|
| [`../HANDOFF.md`](../HANDOFF.md) | design source of truth (Portuguese) |
| [`../ACCEPTANCE.md`](../ACCEPTANCE.md) | acceptance criteria AC-01 … (Portuguese) |
| [`../LICENSES/README.md`](../LICENSES/README.md) | dependencies and their licences |
| [`../tests/golden/README.md`](../tests/golden/README.md) | golden files and their history |
| [`../tools/recovery/README.md`](../tools/recovery/README.md) | the backup scripts |
