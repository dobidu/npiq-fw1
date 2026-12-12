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

## Checkpoints — pending

- [leitura] Carlos: Pico `info` + `dump` + `compare`, torch on the ENV/LFO hole → AC-3, HANDOFF §3.
- Decision: open or hold M0.
