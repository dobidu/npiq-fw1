# tools/recovery

Read-only backup tooling for the FM-1. See `../../docs/RECOVERY.md` for the procedure.

| File | What |
|---|---|
| `backup_unit.py` | Wrapper around the pinned MvaveFM1Unbricker: `check`, `package`, `backup`, `compare`. Starts only the Unbricker's `backup` and `extract`. |
| `test_backup_unit.py` | Tests. Every Unbricker run uses its mock device (`--dry-run`). |

```sh
python3 -I tools/recovery/test_backup_unit.py     # needs the pinned Unbricker at ~/npiq-private/tools/MvaveFM1Unbricker
```

Python standard library only. Runs on Windows and Linux.
