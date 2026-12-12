# 01-03 — Evidence

Plan: `01-03-PLAN.md`. Host part applied 2026-12-12, on Carlos's instruction
("Start 01-03 host part") while 01-02 waits at its backup checkpoint.
No device was touched. Nothing was written to the Pico or the FM-1.

## Deviations

- **D1 — order.** 01-03 tasks 1–2 run before 01-02 is unified (01-03 `depends_on` 01-02).
  Approved by Carlos. AC-3 and the checkpoints still need the 01-02 cable dump.
- **D2 — UF2 not compiled (AC-1).** `arm-none-eabi-gcc` is not installed and needs `sudo`.
  Per the audit, the official release UF2 is the primary path; it is hash-checked against
  GitHub's published digest and the release tag resolves to the pinned commit. A local build
  for comparison stays optional: `sudo apt install gcc-arm-none-eabi` (Carlos), then
  `cmake -S . -B build -DPICO_SDK_PATH=… -DPICO_BOARD=pico && make -C build fm1_transporter`
  with pico-sdk 2.2.0.

## Task 1 — Transporter UF2 and source review (host)

/embedded-systems invoked before the task.

| Item | Value |
|---|---|
| Source | `~/npiq-private/tools/FM-1-transporter`, `git rev-parse HEAD` = `14fd4dfe08b5afb403693142b07fcb21a95092ba` |
| Release | `v0.1.0` → commit `14fd4dfe…` (GitHub API, checked earlier on 2026-12-12) |
| UF2 | `fm1_transporter_pico.uf2`, 167424 B, sha256 `91822ed2875d953d88f5c35a4ef3cbec85744fc9e9c7d90a9599310a97a0f890` = published digest |
| Loader | jl-uboot-tool `adb3f18889e88ac512ce0a3c4d8cc3d3cb30696a`, `data/loaderblobs/usb/wl82loader.bin`, 24064 B, sha256 `d41da6126760c9d66660bcc0cac8d27d221806c5e369a8036921efe68dca5376` = expected |
| Goes to Carlos | the official UF2 (reproducible by tag + digest; no local toolchain needed) |

Source review (read-only), `src/transporter_proto.c` and `tools/fm1t.py`:

- `info` → `jl_info()`: loader upload to the FM-1's RAM (`CMD_WRITE_MEMORY`) and
  `CMD_READ_KEY`/flash-ID query. No `CMD_ERASE_SECTOR` (0xFB01) or `CMD_WRITE_FLASH` (0xFB04).
- `dump` → `read` → `do_read()` → `jl_flash_read()` in chunks, 3 retries, CRC32 at the end.
  On a CRC mismatch `fm1t.py` exits before saving.
- Erase/write exist only in `jl_flash_write_sector()`, reached only from the `wsec` line command
  (`fm1t.py write --write`, `selftest-write --write`). The firmware limits it to
  `[0x4000, 0x93000)` but **does not check the flash ID**; the `0x856014` check is only in
  `fm1t.py write`. RECOVERY.md forbids `write`, `selftest-write`, `ramrun`, `runapp` and the web app.
- `fm1t.py` finds ports only on macOS (`/dev/cu.usbmodem*`); Windows/Linux need `--port`.
- The official UF2 does not embed the loader: `--loader wl82loader.bin` uploads it to the Pico's RAM
  (`ldr`), and the Pico sends it to the FM-1's RAM.
- `info` prints `expected … flash 856014: NO` for this unit's `0xB36014`: expected.

LICENSES/README.md: rows added for FM-1 Transporter (MIT), Pico-PIO-USB (MIT),
jl-uboot-tool (MIT; loader blob of JieLi origin, RAM only).

## Task 2 — Runbook and checklist

- `docs/RECOVERY.md` › "Hardware key (read-only)": hash checks, wiring GP0→D+, GP1→D−,
  GND→GND, VBUS taped off, multimeter check, plan-B MicroPython wiring warning, connection order,
  allowed commands, stop rule, `rekey` path for V16 / no firmware, `compare` against the cable dump,
  forbidden commands. (AC-2)
- `docs/M0-CHECKLIST.md`: 9 rows, one per ROADMAP M0 criterion; 3 met (with evidence), 6 pending;
  mul64 clock effect proposed as accepted-as-deferred, awaiting Carlos. (part of AC-4)

## Prep while waiting for the Pico (2026-12-12, host only)

Carlos: "let's do the most we can without the pico". Nothing ran against the FM-1 or a
Pico; `fm1t.py` was not run (scope limit).

| Step | Result |
|---|---|
| Transporter clone on Windows (`-c core.autocrlf=false`) | `C:\Users\carlo\npiq-private\tools\FM-1-transporter`, HEAD `14fd4dfe…`; `fm1t.py` sha256 `89f7cf4e…` = WSL copy |
| UF2 + loader staged in `npiq-private\pico\` (Windows and WSL) | `91822ed2…` and `d41da612…`, both match |
| `pyserial` in the Windows venv | 3.5 |
| `tools/recovery/pico_readonly.ps1` | hash checks; port probe (VID 2E8A) with `status`; `info` with ID check (stop rule); `dump --compare`; `backup_unit.py compare` against the newest verified cable backup; only `status`/`info`/`dump`. Parser: 0 errors. Dry test against a fake `fm1t.py` in a scratch copy (random 1 MiB ref, `-Port COM99`, no serial port opened): normal path status → info → dump → compare `consistent`, exit 0; wrong flash ID → `STOPPED … no dump`. Scratch removed. **Not run against hardware** |
| `backup_unit.py compare` on the two cable copies | all 7 regions `same`, `RESULT: consistent`, exit 0 (checks the compare path the script uses) |
| `docs/RECOVERY.md` | new "One click (Windows)" subsection |
| `docs/M0-ROUNDTRIP.md` [M0] | AC-01 round trip step by step (fresh backup → `fm1_install.py hello.fwsc` → checks → `full-restore --image <own dump>` after `--plan-only` → V15 check + compare). Write ranges checked in source: fm1-base loader `LDR_APP_LO 0x4000`, update records `0xE0000`–`0xFBFFF` (overlaps factory voices; the dump return covers it); fm1-base firmware honours the soft key (`main_fm1.c:1746`); Unbricker `softkey` accepts any `FM-1_<digits>`; boot guard: 2 failed boots → safe mode, 4 → ROM boot |
| M0 kit staged in `npiq-private\m0\` | `hello.fwsc` `de23ce90…`, `fm1_install.py` `1db8bfd8…`, `fm1ports.py` `fb964595…`; `mido` in the venv. Only `fm1_install.py --help` was run (local) |

Hole between ENV and LFO: Carlos looked with a torch, nothing visible; the manual mentions
no microphone → HANDOFF §3 [FATO] (commit `03b4a15`).

## Checkpoints — closed 2026-12-12

- [leitura] Pico `info` + `dump` + `compare` → AC-3: **left pending** (Pico arrives later,
  USB-C pigtail on Monday). Run `pico_readonly.ps1` when the parts arrive. Torch on the hole: done.
- Decision, open or hold M0: **hold** (Carlos, 2026-12-12). His words: "Let's change the rules,
  so we can proceed: I'll take the risk, since that the worst thing it can happen is totally
  handleable. But let's close 01-03 now with the Pico test left pending and M0 kept closed,
  then start planning phase 2. I'll decide later whether to begin writing to the FM-1 without
  the pico working." Risks given to him before the decision: a power cut during a write can
  leave the unit dark and reachable only through the hardware key; the Pico is untested
  upstream; no Transporter write route has been tested on `0xB36014`.
