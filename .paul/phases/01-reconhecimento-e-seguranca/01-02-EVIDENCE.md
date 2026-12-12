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
