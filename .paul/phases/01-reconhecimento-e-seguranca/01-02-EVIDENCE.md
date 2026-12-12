# 01-02 Evidence

Plan: `01-02-PLAN.md`. Tasks 1–2 executed 2026-12-12 in an autonomous session. Carlos's instruction before sleeping, "do as much as you can for 6h", was taken as approval for the host-only tasks. The run stopped at the device checkpoint (task "[leitura] Carlos faz o backup real").

`/embedded-systems` was loaded in this session (before 01-01 task 3) ✓.

## Task 1 — Unbricker pin and wrapper

| Step | Result |
|---|---|
| `git clone https://github.com/Quixotic7/MvaveFM1Unbricker ~/npiq-private/tools/MvaveFM1Unbricker`; checkout `331f848c…` | HEAD `331f848c96842bd7e3d4ab4bcdc05604fe64f9a2` = `origin/main` HEAD ✓ |
| `sha256sum fm1_unbrick.py` | `263df4278177a6707730227a9e88917f31f712a0a82efa0cf7911293de443ec7` (pinned in the wrapper) |
| Code read: `connect()` | `--dry-run` → `mock_device()` before any device discovery |
| Code read: `cmd_info`, `cmd_backup`, `take_backup`, `read_flash` | read-only: `flash_read` only. The single erase/write gate is `_check_mutable` (via `erase_range` / `write_range` / `write_and_verify`), reached only from restore, full-restore and repair-settings |
| Wrapper | `tools/recovery/backup_unit.py` 1.0.0: allowlist `{backup, extract}`; forbidden `--i-know --yes --force-write --include-unit-data --other-head --image --plan-only --factory`; CLI subcommands `check package backup compare` only |
| Smoke | `check` exit 0; `package` with a random file exit 1 ("NOT an official … package"); `restore` exit 2 (argparse) |

## Task 2 — tests (mock only) and runbook

`python3 -I tools/recovery/test_backup_unit.py` → **Ran 17 tests, OK**:

```
Compare.test_regions                                      ok
Rules.test_cli_has_no_write_commands                      ok
Rules.test_cli_rejects_override_flags                     ok
Rules.test_forbidden_options                              ok
Rules.test_mock_options_need_dry_run                      ok
Rules.test_only_backup_and_extract                        ok
WithUnbricker.test_backup_writes_nothing_to_the_device    ok   (in-process: mock ops == [] after backup)
WithUnbricker.test_flaky_read_fails_and_marks             ok   (exit 1, -FAILED, nothing copied, no OK)
WithUnbricker.test_happy_path_same_device_ok              ok
WithUnbricker.test_happy_path_two_devices                 ok   (/dev/shm = second device)
WithUnbricker.test_inside_git_repo_refused                ok
WithUnbricker.test_nested_destinations_refused            ok
WithUnbricker.test_pin                                    ok
WithUnbricker.test_pin_mismatch                           ok
WithUnbricker.test_same_device_refused                    ok
WithUnbricker.test_sync_folder_refused                    ok
WithUnbricker.test_wrong_flash_id_fails_and_marks         ok
```

The mock images are pseudo-random (seeded), generated in temporary folders and removed afterwards. No test runs without `--dry-run` (`run_backup()` asserts it). After the run: nothing was left in `/dev/shm`, and `git status` shows only the new source files.

`docs/RECOVERY.md` (AC-5) and `tools/recovery/README.md` were written, and the MvaveFM1Unbricker row was added to `LICENSES/README.md`.

## Pending (checkpoint, Carlos) — AC-6

Not yet done: the real backup, the V15/V16 identity, the dump sha256, the two locations.

## AC-6 — partial, 2026-12-12 05:40–05:50 (Claude, on Carlos's request "can you do the cable backup from here?")

Run from WSL through `powershell.exe` (Windows native path; answers CONTEXT.md question 5).

| Step | Result |
|---|---|
| FM-1 on Windows | `FM-1 Audio` and `FM-1 Midi`, `USB\VID_4C4A&PID_C755`, status OK |
| Destinations | primary `C:\Users\carlo\npiq-private\backups` (C:, NVMe, disk 2), secondary `E:\fm1-backups` (E:, SATA, disk 0): two physical disks, neither under OneDrive |
| Unbricker clone | first clone hashed `0d17598c…`: Git for Windows `core.autocrlf=true` had turned LF into CRLF (stripping CR gives exactly `263df427…`). Re-cloned with `core.autocrlf=false`: commit `331f848c…`, sha256 `263df4278177a6707730227a9e88917f31f712a0a82efa0cf7911293de443ec7` |
| `setup` | venv `C:\Users\carlo\npiq-private\venv` (Python 3.14.3); first pip run failed on a permission-denied file in the pip cache; with `PIP_NO_CACHE_DIR=1`: "jl-uboot-tool OK: commit adb3f188…, wl82 loader sha256 d41da612…", "Setup complete." |
| `python-rtmidi` | 1.5.8, built and installed in the venv |
| `backup_unit.py check` | exit 0 (pin + sha256) |
| Step 1 `softkey` (no terminal → stops before the key) | `FM-1 port out 'FM-1 Midi 2', in 'FM-1 Midi 1'`; **`Identity FM-1_015 = M-VAVE stock firmware V15`**; "no terminal to confirm on" → nothing sent |
| Official package | not on the PC. M-VAVE now serves **V16** (`d017fb65…`, release note 2026-10-20). Genuine **V15** fetched from the Internet Archive (capture 2026-10-09): sha256 `db1642b2b6fa5c2cccb11ffd13878068bb28601678d3644049f99dc40e7edb8a`; `backup_unit.py package` exit 0 ("V15 hash verified", firmware region `6edf3c37…`). Stored in `~/npiq-private/FM-1.fwsc` and `C:\Users\carlo\npiq-private\FM-1.fwsc`; V16 kept as `FM-1_V16.fwsc` |
| Steps 2–3 (elevated) | `Start-Process -Verb RunAs` → "A operação foi cancelada pelo usuário" (UAC prompt declined or not answered). **Nothing was sent to the FM-1; no backup taken.** Not retried. |

Follow-up: `tools/recovery/backup_windows.ps1` (one click, steps 2–3, logs to
`npiq-private\scripts\backup-run.log`) staged with `backup_unit.py` in
`C:\Users\carlo\npiq-private\scripts\`; PowerShell parser: 0 errors. Not run.

Still pending for AC-6: dump sha256 and the two verified copies.
