# 01-01 Evidence

Plan: `.paul/phases/01-reconhecimento-e-seguranca/01-01-PLAN.md` · executed 2026-12-12 · host only, no device contact.

## Tool versions

| Tool | Version |
|---|---|
| OS | Ubuntu 24.04.4 LTS, WSL2 kernel 6.18.33.2-microsoft-standard-WSL2, x86_64 |
| python3 | 3.12.3 |
| cc | gcc 13.3.0 (Ubuntu 13.3.0-6ubuntu2~24.04.1) |
| git | 2.43.0 |

## Task 1 — hygiene, licences, AC-01

| Step | Command / check | Result |
|---|---|---|
| GPL text | `cp /usr/share/common-licenses/GPL-3 LICENSE` (and `LICENSES/GPL-3.0-only.txt`) | sha256 `3972dc9744f6499f0f9b2dbf76696f2ae7ad8af9b23dde66d6af86c9dfb36986`; byte-identical to Dinghy and Felucca LICENSE |
| Ignore test | 9 fake files (`backups/x.bin`, `dumps/x.bin`, `fm1-dump.bin`, `qualquer/x.bin`, `x.img`, `x.dump`, `FM-1.fwsc`, `x.ufw`, `app/hello/build/x`) → `git check-ignore -q` | 9/9 ignored; `git status --porcelain` lists 0; fakes removed |
| ACCEPTANCE.md AC-01 | XIAO → Pico (read-only with 0xB36014) + Unbricker restore | edited |

**Deviation D1:** the plan (audit-added) gave `8ceb4b9e…` as the FSF COPYING sha256. That hash was wrong. Every GPL-3.0 copy available, including Ubuntu's base-files copy of the FSF text, hashes to `3972dc97…`. The system copy was used as an independent trusted source.

## Task 2 — submodule, toolchain

### Submodule

| Item | Value |
|---|---|
| `git submodule add https://github.com/charlesvestal/fm1-base platform/fm1-base` | exit 0 |
| fm1-base | `146c05cbfff401566e0d139177ea7a2c774a7b0a` (2026-12-11), reachable from `origin/main` ✓ |
| felucca-bsp (nested) | `eb01a61b0a0fb0a356aadd34838ae6f215f1654b` |

### AC-7 — tooling scan (before any fm1-base tool ran)

Pattern: `/dev/|pyusb|usb\.core|import serial|serial\.Serial|hid|sg_|fm1_install|ram_run|fm1ports|usbip|fm1_backup|fm1_remote|fm1_mirror|fm1_files|fm1_debug|fm1_companion`

| File | Hits | Verdict |
|---|---|---|
| tools/setup_toolchain.sh (177 l., read whole) | `/dev/null` redirects only | **clean**: curl `--proto =https`, sha256 vs lock, tar, git sparse checkout. Writes only into `fm1-base/.toolchain` and `.venv` |
| tools/build.py (2630 l.) | doc-string mentions of fm1_remote/mirror/backup/install/files/companion; `import ram_run` (l.1797); `fm1ports.js` copied into the web emulator bundle (l.2353, `--web` only) | **clean**: no `/dev`, no USB/serial import. subprocess calls = compiler/objdump, git, emcc (web), app generators (`gen`, `conf_gen`, none in template), container tool only when `use_docker()` (native Linux x86-64 → false unless `JIELI_DOCKER=1`) |
| tools/ram_run.py | imports `re` only; `in_ram_text` parses `nm` symbols | **clean**: despite its name, static symbol analysis, not the device RAM runner |
| tools/ramcode.py, romref.py, stack_depth.py, stack_ir.py | imports `re`, `bisect`, `argparse`, `json`, `struct`, `sys` | **clean**: static disassembly analysis |
| tools/fm1pkg_make.py, boot_pack.py, firmware_json.py, lz4blk.py | none | **clean** |

**Deviation D2:** `setup_toolchain.sh` installs into the repo (`.toolchain/`, `.venv`), not into `~/.jieli`. Both are git-ignored by fm1-base. To keep the submodule's working tree untouched as the plan requires, its steps were reproduced by hand into `~/.jieli` and `~/fw-AC79_AIoT_SDK` (same pinned URL, same sha256, same commit). `build.py` reads `JIELI_TOOLCHAIN` / `AC79_SDK` (l.541, l.1157).

### Toolchain and SDK (by hand, same checks as setup_toolchain.sh)

| Step | Command | Result |
|---|---|---|
| Download | `curl --proto '=https' --tlsv1.2 -fL --retry 3 https://jl-update.oss-cn-shenzhen.aliyuncs.com/jieli-linux-toolchains-20260730.1.tar.xz` (to scratchpad/dl) | exit 0, 26,027,508 bytes |
| Hash | `sha256sum` | `a1545cddbc451a06bac43eb5cd96d831470c42a97c5c0b1f98879a20fc7647bd` = lock ✓ |
| Unpack | `tar -xf … -C ~/.jieli.new && mv ~/.jieli.new ~/.jieli`; `.pin` written; `ln -sfn jieli-linux-toolchains-20260730.1 ~/.jieli/toolchain` | exit 0; `pi32v2/bin/clang -> ../../common/bin/clang` |
| SDK | `git clone --depth 50 --no-checkout --filter=blob:none --branch AC79NN_SDK_V1.2.1_2023-12-13 https://gitee.com/Jieli-Tech/fw-AC79_AIoT_SDK.git ~/fw-AC79_AIoT_SDK`; sparse-checkout of the 3 files; `checkout d179b448…` | HEAD `d179b4484759423312073f5fbb232501aa491047` ✓ |
| SDK files | `sha256sum` vs `build.py` `SDK_SHA256` | uboot.boot `4e3b4c22…` ✓ · cfg_tool.bin `27657995…` ✓ · cfg/eq_cfg_hw.bin `41167491…` ✓ |
| MPL text | `cp platform/fm1-base/LICENSE LICENSES/MPL-2.0.txt` | sha256 `fab3dd6bdab226f1c08630b1dd917e11fcb4ec5e1e020e2c16f83a0a13863e85` |
| Submodule clean | `git -C platform/fm1-base status --porcelain` | 0 lines ✓ |

Downloads in this plan: (1) the toolchain URL above; (2) the gitee SDK repo (sparse, 3 files); (3) the GitHub fm1-base and felucca-bsp clones. Nothing else.

## Task 3 — app/hello (host and target)

`/embedded-systems` loaded before starting.

| Step | Command | Result |
|---|---|---|
| Copy | template → `app/hello`: app.c, app.h, words.tsv, .gitignore, tests/basic.txt, tests/screens.txt; fm1.toml rewritten | `site/`, `docs/`, `docs/img`, `.github/`, `tests/companion.txt` not copied; MPL SPDX headers kept on app.c/app.h; fm1.toml carries `SPDX-License-Identifier: MPL-2.0` + derivation note |
| Config key | `lcd_slow_newer` confirmed in build.py l.206 / l.2131 (`-DFM1B_LCD_SLOW_NEWER=1`); `lcd_panel` on by default (OPT_ON) | ok |
| id_prefix | `FM-1_4796`; build.py requires `FM-1_\d+` (l.2541); 188 known identities checked: no `FM-1_47*`, none a prefix of ours | ok (provisional) |
| Host build | `python3 platform/fm1-base/tools/build.py app/hello --host` | exit 0; warnings: unused statics in upstream `host/plat_host.c` (7), missing install/repo/screenshot (firmware.json) |
| Host test, 1st run | `hello_host app/hello/tests/basic.txt app/hello/build/host-out` | **exit 1**: 16 FAIL, all Bluetooth (script written for `ble = true`) |
| Host test, adapted | Bluetooth blocks replaced by "Bluetooth absent" checks (D3) | **exit 0, 31 ok, 0 FAIL**; boot.png, controls.png, key.png, touch.png, master.wav, note.wav, midi_out.txt |
| Host screens | `hello_host app/hello/tests/screens.txt app/hello/build/screens-out` | exit 0 |
| Target build | `AC79_SDK=~/fw-AC79_AIoT_SDK python3 platform/fm1-base/tools/build.py app/hello` | exit 0; 1 warning: unused `supply_t` in upstream `device/main_fm1.c:1467` |
| clang | `~/.jieli/toolchain/pi32v2/bin/clang --version` | clang version 4.0.1 |

### Target build checks (verbatim)

```
loader: image 16048 B at 0x1c0a800, bss end 0x1c15fb0
loader: ota.bin 13739 B
  ok    .ram_text: 1048 insns, no calls
  ok    no 64-bit multiply inlined beside a load
  ok    no soft-double routines (single-precision FPU only)
  ok    image 86260 B; RAM code .ram_text 3408 B of 32768; RAM .data+.bss 27940 B of 98304; pool 69384 B of 344064
  ok    register access: felucca-bsp only (device/, include/ and the app clean)
package  app/hello/build/hello.fwsc  616895 B, identity FM-1_479600
build    91FB9C0B
```

### Artefact hashes (not committed, not flashed)

| File | sha256 |
|---|---|
| hello.fwsc | `de23ce9027d37f9d2150a4c41da23acb118c97643a753f042f4144e2ff75b09c` |
| hello.bin | `53e7a1e0f9f4e850d1b5672ad24ad4682d96c92f9c80bd81867bb69e7950eee9` |
| loader/ota.bin | `abc0d7e0c7a8db08bfa27aa72cbcf57209dbfb07e6341270e0b84be085c238bc` |
| host-out/master.wav | `0378f7f6cd177cc28a3165ebdec8d13112e88e18a0dfeb6b101d819d69039320` |
| host-out/note.wav | `17b3cfa1012be91a79b51bf2a53925aff300600dc4e89ce1df6bbc2867cbc294` |
| host-out/boot.png | `49d336741e65d9566d28b53058906c30a4314f095ea893525aa1723c7902ab5d` |

**Deviation D3:** the template's `tests/basic.txt` checks Bluetooth (REC toggle, scan, BLE links). With `ble = false` (a plan requirement) those 16 checks cannot pass. Our copy replaces them with checks that Bluetooth is absent and MIDI goes to USB only (`expect ble 0`, `expect_no_out BLE/BLE-DEV`, `expect_out USB`). The non-Bluetooth checks are kept unchanged.

### Device-tool check

No command run in this plan invoked fm1_install, fm1_backup, fm1ports, ram_run (the device RAM runner), fm1_remote, fm1_mirror, fm1_files, fm1_debug, tests/run_tests.sh or the web installer. No `/dev/tty*`, `/dev/sg*` or USB device was opened. The only binaries run were build.py, the host simulator `hello_host`, JieLi clang via build.py, `clang --version`, curl, git, tar and sha256sum.
