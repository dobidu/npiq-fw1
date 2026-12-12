# Building npiq FW-1

> **Images are never flashed before the M0 gate.** Building a `.fwsc` is safe;
> installing it on an FM-1 is not allowed until Carlos approves M0
> (see `../ACCEPTANCE.md` and `../HANDOFF.md` §7/§11). Do not run any fm1-base
> device tool (`fm1_install.py`, `fm1_backup.py`, `fm1ports.py`,
> `fm1_remote.py`, `fm1_mirror.py`, `fm1_files.py`, `fm1_debug.py`,
> `tests/run_tests.sh`, the web installer).

## Prerequisites

- Linux x86-64 (tested: Ubuntu 24.04 on WSL2, glibc 2.39). The JieLi toolchain
  is Linux x86-64 only; no i386 libraries are needed.
- `python3` ≥ 3.12, `gcc` (host build), `git`, `curl`.
- No container runtime, no `sudo`.

## 1. Fetch the platform

```sh
git submodule update --init --recursive
```

This checks out fm1-base `146c05cb…` with felucca-bsp `eb01a61b…` (see `PLATFORM.md`).

## 2. Toolchain and SDK (outside the repository)

These are the same pins as fm1-base `tools/toolchain.lock`, installed into `$HOME` so
the submodule's tree stays untouched.

```sh
# JieLi toolchain (clang 4.0.1 for pi32v2)
F=jieli-linux-toolchains-20260730.1.tar.xz
curl --proto '=https' --tlsv1.2 -fL -o "$F" "https://jl-update.oss-cn-shenzhen.aliyuncs.com/$F"
echo "a1545cddbc451a06bac43eb5cd96d831470c42a97c5c0b1f98879a20fc7647bd  $F" | sha256sum -c -
mkdir -p ~/.jieli && tar -xf "$F" -C ~/.jieli
ln -sfn jieli-linux-toolchains-20260730.1 ~/.jieli/toolchain   # build.py looks here

# AC79 SDK: only the three files a package needs, at the pinned commit
D=~/fw-AC79_AIoT_SDK
git clone --depth 50 --no-checkout --filter=blob:none \
    --branch AC79NN_SDK_V1.2.1_2023-12-13 https://gitee.com/Jieli-Tech/fw-AC79_AIoT_SDK.git "$D"
git -C "$D" sparse-checkout set --no-cone /cpu/wl82/tools/uboot.boot \
    /cpu/wl82/tools/cfg_tool.bin /cpu/wl82/tools/cfg/eq_cfg_hw.bin
git -C "$D" checkout d179b4484759423312073f5fbb232501aa491047
```

Expected SDK file hashes (checked by `build.py` on every target build):

| File | sha256 |
|---|---|
| `uboot.boot` | `4e3b4c220dc96641cb5a723f41e68ce41d5261ae9434bb33fbd7f2c59976ded4` |
| `cfg_tool.bin` | `276579954f076886a6a7694f65dc71c034a63a2c204b76749065c0ac7b010d1b` |
| `cfg/eq_cfg_hw.bin` | `41167491bffed4651750719c973d2758adeb9021a5670d02d6a53c85ed80ea7d` |

`JIELI_TOOLCHAIN` and `AC79_SDK` override the default locations.

## 3. Host build and tests

```sh
python3 platform/fm1-base/tools/build.py app/hello --host
app/hello/build/host/hello_host app/hello/tests/basic.txt   app/hello/build/host-out
app/hello/build/host/hello_host app/hello/tests/screens.txt app/hello/build/screens-out
```

Each script exits 0 when every `expect` passes. The output folder gets PNG
screenshots (`boot.png`, …) and WAV renders (`master.wav`, `note.wav`).

## 4. Target build

```sh
AC79_SDK=~/fw-AC79_AIoT_SDK python3 platform/fm1-base/tools/build.py app/hello
```

Output, all under `app/hello/build/` (git-ignored):

| File | What |
|---|---|
| `hello.fwsc` | the update package (identity `FM-1_479600`): **not flashed before M0** |
| `hello.bin` | the app image |
| `loader/ota.bin` | the loader |
| `firmware.json` | metadata for firmware hubs |

### Build checks

Every target build prints fm1-base's static checks. First recorded run (2026-12-12):

```
ok    .ram_text: 1048 insns, no calls
ok    no 64-bit multiply inlined beside a load
ok    no soft-double routines (single-precision FPU only)
ok    image 86260 B; RAM code .ram_text 3408 B of 32768; RAM .data+.bss 27940 B of 98304; pool 69384 B of 344064
ok    register access: felucca-bsp only (device/, include/ and the app clean)
```

**mul64 (`mul64_near_loads`): none.** No inlined 32×32→64 multiply sits next to a
16-bit load (the AC791N CPU fault, HANDOFF §4.11). A build that reports one must be fixed by
moving the multiply into a `noinline` helper, never by ignoring the check.

## Identity (`id_prefix`) — provisional

`app/hello/fm1.toml` uses `id_prefix = "FM-1_4796"` (dev identity `FM-1_479600`,
releases `FM-1_4796XXYYZZ`). The update tools match on the `FM-1_` part and the
digits that follow, so a prefix must not lead to the same identity as another
firmware's.

Check done on 2026-12-12: 188 `FM-1_<digits>` identities were collected from
fm1-base, the awesome-fm-1 list and the FM-1 firmwares cloned during research
(Dinghy, Felucca, FM-1-RE, fm1-nes, lunar-modulator, recovery tools, …).
None of them starts with `FM-1_47`, and none is a prefix of `FM-1_4796`. The
factory identities (`FM-1_015`, `FM-1_016`) and the template's `FM-1_11` are not
reused.

`app/npiq/fm1.toml` uses `id_prefix = "FM-1_4797"` (dev identity `FM-1_479700`), so the
test firmware and npiq never share an identity. The same check covers it: no collected
identity starts with `FM-1_47`.

**This is provisional.** Confirm the final prefix before the first public release.

## Differences from the fm1-base template

`app/hello` is the template, cut to what this project needs:

- `ble`, `ble_central` and `companion` are off. JieLi's binary radio libraries
  are not GPL-compatible, so Bluetooth stays off.
- `lcd_slow_newer = true` (newer panel, flash `0xB36014`).
- `licence = "GPL-3.0-only"`.
- Charles Vestal's `site/`, `docs/`, screenshots and release workflow are not copied.
- `tests/basic.txt`: the Bluetooth steps are replaced by checks that Bluetooth is
  absent and MIDI goes only to USB. `tests/companion.txt` is not copied.
