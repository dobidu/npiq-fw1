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

## Task 2 — the panel fixes (host)

### Causes found in the code

| Finding | Cause | Fix |
|---|---|---|
| M0-UI-05 two tempo lines at the bottom | `lcd_blit` (fm1-base device/lcd.c) starts a DMA and returns; `draw_band` wrote the canvas for the next band while it ran (fm1-base's own gfx.c calls `lcd_sync` first: "the last blit may still read cv_px"). LANE 4's transfer then carried the status band's top: the tempo digits | `canvas_take()` (lcd_sync) before draw_band, the opening and app_splash write the canvas; host counter `canvas_raced` |
| M0-UI-03 clean would not turn on | `setup_change` XORed the bit on every call with e ≠ 0: a turn over several frames flipped it on and off | the direction sets the row (clockwise on); OCT+ flips; no change, no flag |
| M0-UI-04 SAVE changed the tempo | released ≥ 300 ms with no key = undo, and undo swaps `bpm100` | `SAVE_UNDO_MS` 1000; 300–999 nothing (`save_idle`); the cue `undo` from 1 s, kept up, taken back by a key or REC |
| M0-UI-01 knob value too fast | `EDIT_HOLD_MS` 800 (HANDOFF 5.5.3) | 1500; `SAY_MS` 2000; HANDOFF 0.9.2 |
| M0-UI-02 navigation "bugada" | HOME and FX navigated only when let go within 300 ms; longer: the help or the legend and nothing at the release. A deliberate press on the panel (or a frame that sees the release late) went nowhere. Also: every page was 0 at boot (read as 1) | `NAV_TAP_MS` 600 for HOME and FX (a turn, a key, or for FX another button meanwhile keeps the screen); held longer: the 07-05 peek kept; pages start at 1 |

Decision on M0-UI-02 (Carlos away: "fazendo o recomendado quando necessário"): first tried "any release navigates";
that broke 07-05's peek (AC-17: a held LAYER shows the legend and the release returns to the same screen, tested
by legend.txt and help.txt), so the window is 600 ms instead. REC and SAVE keep their own rules (arming and undo have
effects).

Encoder-path `^=` grep (audit S2): what remains is `set.rsv[0] ^=` on OCT+'s flip path only (a button, once a
press), `ks.armed ^= 1u` (REC's tap), the SCENE mutes from REC + OP1–OP4 (keys, once a press) and `ui.gtick ^= 1u`
(the wear animation's tick); no knob or encoder flips a state per call. The other knob toggles (FM mono, bandlimit, CLOUD wave,
TAPE reverse) already set by direction.

Simulator time (audit S3): the app's frame runs every 16 ms in the simulator (plat_host.c `ui_due = now_ms + 16`),
so a press or release is seen at the next frame; the limit tests keep a frame or more away from each limit (250,
400, 950, 1100 ms; 1400 / 1600 ms for the 1500 ms hold).

### Scripts

- Timing: `controls.txt`, `time2.txt`, `pitch.txt` wait past 1500 ms where they waited past 800 ms;
  `save.txt` and `setup.txt` hold SAVE 1100 ms for an undo.
- Toggles: `setup.txt` turns counter-clockwise where it turned a row off; new block (multi-frame turns both ways,
  a turn into the current state writes nothing, midi by direction, OCT+ flips).
- FX and HOME: `signal.txt` (450 ms opens, 700 ms peeks, a turn or ARP under FX keeps the screen); `legend.txt`,
  `help.txt` and `setup.txt` peeks held 650 ms.
- New: `save_hold.txt`, `knob_hold.txt`; `canvas_raced 0` in them and after each opening run in `opening.txt`.
- No golden or reference PNG changed.

### The navigation walk

`tests/gen_nav_check.py` (in `make app-test`, seed 708, 400 steps): 1212 checks pass. Seeds 1, 2, 3 also pass. With a
mutant that redraws only band 0 on a new screen, the walk alone fails at once (`stale` 30: bands 1–4).

### fm1-emu (`make emu-nav`, a hint)

23 steps on the 07-08 package: 23 of 23 screens identical to the host simulator as RGB565. Every first-run
difference was 1 in 255 (the two expand RGB565 to 8 bits differently). OCT− is `OCTDN` in fm1-emu's scripts.
The emulator reads a DMA's bytes when it starts (fm1-soc lib.rs, SPI1 CNT), so M0-UI-05's tear cannot show there.

### Verification (2026-12-28)

| Check | Result |
|---|---|
| make HCC=gcc test / HCC=clang test / sanitize / cost / ui-rules | rc 0 each |
| make app-test | rc 0 (all scripts incl. save_hold, knob_hold; navigation walk 1212 checks) |
| make app-device | rc 0; .app_ram 46 064 B (line 46 080, unchanged); image 285 428 B; SRAM free 12 368 B (8 192 spare kept) |
| make emu-nav (hint) | 23 of 23 identical |
| git diff core/ platform/ | empty |
| mutation scripts (23) | every mutant caught; mutate_m0ui 20/20; mutate_layers' HOME tap pattern brought up to NAV_TAP_MS (38/38) |

No STOP line crossed.

## Package

| File | sha256 | Size |
|---|---|---|
| `app/npiq/build/npiq.fwsc` (07-08) | `fa16c89f66ea40073283304b474d8aa6268906ca338a1510f220fcdd3d9f9be4` | 616 895 |

Not installed. The install is step 1 of `docs/DEVICE-TEST-07-08.md` (WRITE, Carlos confirms).

## Second device session (2026-12-28, after UNIFY)

Carlos ran `docs/DEVICE-TEST-07-08.md` on Windows with the 07-08 package (`fa16c89f…`) installed:

- the 07-08 fixes 2.1–2.10, incl. M0-UI-05 (one tempo line) and the HOME/FX slow taps: ok;
- navigation table: ok. LFO and EDIT showed `none`: expected with focus KIT at boot (PITCH and SOUND have nothing for KIT and TAPE; docs/CONTROLS.md); FM or CLOUD in focus shows them;
- B1: "1min tocando sem corte". The M1 gate is approved; 03-08 closed;
- block C (SETUP and save over a power cycle, Ableton USB-MIDI, USB clock and `int`, legends and help): "tudo ok".

AC-20's ≤ 1 ms timing and the CPU cost on the unit were not measured here (phase 8).
