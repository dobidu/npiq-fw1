# Licences

npiq FW-1 is licensed under **GPL-3.0-only** (see `../LICENSE`).

Dependencies are admitted only under GPL-3.0-only-compatible licences:
MIT, Apache-2.0, CC0, OFL and MPL-2.0 (see HANDOFF.md §4.3).

| Dependency | Licence | Where | Source | Pinned commit |
|---|---|---|---|---|
| fm1-base | MPL-2.0 | `../platform/fm1-base` (git submodule) | https://github.com/charlesvestal/fm1-base | `146c05cbfff401566e0d139177ea7a2c774a7b0a` |
| felucca-bsp | MPL-2.0 | `../platform/fm1-base/bsp` (nested submodule) | https://github.com/hugelton/felucca-bsp | `eb01a61b0a0fb0a356aadd34838ae6f215f1654b` |
| `app/hello` | MPL-2.0 (derived) | `../app/hello` | derived from fm1-base/template (MPL-2.0); files keep their MPL-2.0 notices | `146c05cb…` |
| MPL-2.0 text | — | `MPL-2.0.txt` | copy of fm1-base `LICENSE`, sha256 `fab3dd6bdab226f1c08630b1dd917e11fcb4ec5e1e020e2c16f83a0a13863e85` | `146c05cb…` |
| MvaveFM1Unbricker | MIT | external tool, not vendored (`~/npiq-private/tools/`) | https://github.com/Quixotic7/MvaveFM1Unbricker | `331f848c96842bd7e3d4ab4bcdc05604fe64f9a2` |
| fm1-emu (fm1-live) | MIT | external tool, not vendored (`~/npiq-private/tools/fm1-emu`, tools/emu/fm1emu.sh); a hint, never a gate (docs/EMULATOR.md) | https://github.com/joakimeriksson/fm1-emu | `6aa022580b3f264b58ff60a73896436c0775c5e8` (v0.6.0) |
| FM-1 Transporter | MIT | external tool, not vendored (`~/npiq-private/tools/FM-1-transporter`); Pico UF2 from release `v0.1.0` (sha256 `91822ed2…7a0f890`) | https://github.com/kurogedelic/FM-1-transporter | `14fd4dfe08b5afb403693142b07fcb21a95092ba` |
| Pico-PIO-USB | MIT | inside the Transporter UF2 only | https://github.com/sekigon-gonnoc/Pico-PIO-USB | as pinned by the Transporter |
| jl-uboot-tool (`wl82loader.bin`) | MIT (tool); loader blob of JieLi origin, sent to the FM-1's RAM, never part of our firmware | external, fetched by `fm1_unbrick.py setup` | https://github.com/kagaimiq/jl-uboot-tool | `adb3f18889e88ac512ce0a3c4d8cc3d3cb30696a` |
| GPL-3.0 text | — | `GPL-3.0-only.txt`, `../LICENSE` | Ubuntu `/usr/share/common-licenses/GPL-3` (FSF text), sha256 `3972dc9744f6499f0f9b2dbf76696f2ae7ad8af9b23dde66d6af86c9dfb36986` | — |

## Notes

- **MPL-2.0 in a GPL-3.0-only firmware.** No fm1-base or felucca-bsp file carries the
  "Incompatible With Secondary Licenses" notice, so they combine with GPL code
  (MPL-2.0 §3.3; fm1-base `LICENSING.md`). MPL-2.0 files keep their own licence
  and notices; changes to them are published under MPL-2.0. The firmware as a
  whole is distributed under GPL-3.0-only.
- **Build tools, not linked.** The JieLi toolchain (clang 4.0.1, pi32v2) and three
  files of the JieLi AC79 SDK (`uboot.boot`, `cfg_tool.bin`, `cfg/eq_cfg_hw.bin`,
  pinned by sha256 in fm1-base `tools/build.py`) are used to build and package the
  image. They live outside this repository (`~/.jieli`, `~/fw-AC79_AIoT_SDK`) and
  are never committed. The FM1 Open SDK is not used.

- **JieLi radio libraries.** fm1-base can link JieLi's binary Bluetooth/Wi-Fi
  libraries (`ble = true`, `wifi = true` on JieLi's stack). Linking them into
  GPL code would need a GPL §7 permission from every copyright holder, so npiq
  FW-1 never enables them. If radios are ever needed, only fm1-base's own stacks
  (`ble_stack = "own"`, `wifi_stack = "own"`) are acceptable.
