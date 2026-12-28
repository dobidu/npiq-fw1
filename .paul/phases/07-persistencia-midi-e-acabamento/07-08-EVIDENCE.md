# 07-08 Evidence

## Task 1 — the first device session (2026-12-28, Windows)

Source: Carlos's private notes (`$HOME\npiq-private\m0\notes-2026-12-28.md`, outside git). Tool outputs and hashes
are quoted. No dump and no flash content is in the repo.

### M0 decision

- Question (step 0 of the handoff): "Você abre o M0 agora, sem a chave Pico testada (#8), assumindo o risco?"
- Carlos: "sim".
- Recorded in `docs/M0-CHECKLIST.md` (Decision table, gate state, row #9).

### Pre-flight (read only)

| File | sha256 | Match |
|---|---|---|
| `hello.fwsc` | `de23ce9027d37f9d2150a4c41da23acb118c97643a753f042f4144e2ff75b09c` | yes |
| `npiq.fwsc` (07-07) | `0b521e92bc5e570873802f52c829291e152c29aa60670c1be2f3b0385d1238dc` | yes |
| `fm1_install.py` | `1db8bfd87578576537bf940d2d614e7d89da36f6d49c02cfed7a017caa06bccb` | yes |
| `fm1ports.py` | `fb964595be38f9c05407398166c46d12ca9358d226837f6c4a016251c3bdf669` | yes |

### AC-01 round trip (docs/M0-ROUNDTRIP.md)

| Step | Result |
|---|---|
| 1 Fresh backup (read) | Soft key identity `FM-1_015`; chip key `0x980F`, flash `0xB36014`; two reads identical, sha256 `c8d3d829129cafc4d1d58cb86189d6841a5ece4bc5753ca921bf86f50f182987` = the 2026-12-12 factory dump; `backup_unit.py compare`: every region `same`, `RESULT: consistent`; primary and secondary copies |
| 2 Install hello (WRITE, confirmed) | `package: FM-1_479600` … `writing 100%` … `done: the FM-1 runs FM-1_479600` |
| 3 Check hello (read) | `--info`: `FM-1_479600 [running] port: HELLO FM-1 1`; panel: screen, keys, sound, MASTER, power cycle all yes; `--info` again the same |
| 4 Plan the return (read) | `boot head on the unit now: the stock V15 bootloader (sha256 verified)`; `148 sectors differ: head 0, firmware 143, data 5`; `PLAN ONLY: nothing written (drop --plan-only to write 148 sectors)`. Deviation: the `head unchanged` / `kept` lines the doc asked for are printed only at step 5 (`--plan-only` returns first) → doc fixed. Independent sector diff of the own dump against the hello state: the same 148 (data `0x93000`, `0xE5000`–`0xE8FFF`); Bluetooth, voices, `0xFC000`, `key_mac` same |
| 5 Return (WRITE, confirmed, `FULL`) | Confirmation: `head unchanged`; `write 148 sectors of 4 KiB: 0x04000..0x93FFF, 0xE5000..0xE8FFF`; `kept this unit's Bluetooth data 0xE9000..0xE9FFF and key_mac 0xFF000..0xFFFFF`. `read-back sha256 c8d3d829…2987 equals the expected image byte for byte`; `148 sectors written and verified (head: unchanged)` |
| 6 Check V15 (read) | Panel: the old firmware, working; `--info`: `FM-1_015 [running] port: FM-1 Midi 1`. Last cable backup skipped by Carlos (the read-back already proved the flash) |

**AC-01: PASS** (install path and way back proven on the unit; the head never written).

### npiq install (WRITE, confirmed)

`package: FM-1_479700 (npiq.fwsc)` … `done: the FM-1 runs FM-1_479700`; `--info`: `FM-1_479700 [running] port: npiq FW-1 1`.
The unit was left running npiq 07-07.

### 02-05 block A (after one power cycle)

| Item | Result |
|---|---|
| A1 opening (bidu → npiq, fm-1 → fw-1) | yes |
| A2 STAGE, demo stopped, 6 bands, legible | yes |
| A3 LEDs (SEQ lit, demo steps) | yes |
| A4 keys / encoders / buttons | yes, finding **M0-UI-01**: "a interação com os knobs está meio estranha, muito rápido a visualização do que muda, não dá pra ver às vezes" |
| A5 sound on the keys, no noise or clicks | yes |

**02-05: PASS** with M0-UI-01.

### 03-08 block B (M1 gate)

| Item | Result |
|---|---|
| B1 PLAY, 4 TRACKS, ≥ 1 min with no dropout | "toca"; the minute without a cut **not stated in words** |
| B2 DRAG / JITTER / RICOCHET audible | yes |
| B3 no dropout while moving them | yes |
| B4 swing convinces | yes |

**M1: PASS by Carlos's ear, B1 to confirm.** 03-08 stays open with B1 as its only item.

### Phase 7 block C (stopped)

Carlos: "a navegação está bem bugada, não consegui ativar o clean, o save mudou o tempo etc... tem muito problema,
aparentemente".

- **M0-UI-02:** navigation "bem bugada"; where and how not given.
- **M0-UI-03:** SETUP clean could not be turned on.
- **M0-UI-04:** SAVE changed the tempo.
- **M0-UI-05** (reported in WSL during 07-08 APPLY): "a última linha às vezes fica duplicada (por exemplo, quando mudo o tempo, fica duas linhas de tempo uma acima da outra, na parte de baixo da tela)".
- Not tested: C2 (SETUP over a power cycle), C3 (USB-MIDI into Ableton, AC-20), C4 (USB/TRS clock), CPU cost, legend legibility.

### Private paths

The tracked files that named the Windows user's home (`01-02-EVIDENCE`, `01-03-EVIDENCE`, `CONTEXT`, `M0-CHECKLIST`,
`M0-ROUNDTRIP`, `RECOVERY`, STATE, the archived handoff) now write `$HOME\…`. Git history before 07-08 still has the old
form (deviation: rewriting history is out of scope).

## Checkpoint (2026-12-28)

Carlos: "faz o recomendado".
- D1-a: undo = SAVE held ≥ 1000 ms with no key, with a cue before the release; a release at 300–999 ms does nothing.
- D2-a: EDIT_HOLD_MS 800 → 1500, SAY_MS 1300 → 2000; HANDOFF 5.5.3 amended (0.9.1).
