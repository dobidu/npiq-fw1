# Enterprise Plan Audit Report

**Plan:** .paul/phases/01-reconhecimento-e-seguranca/01-02-PLAN.md
**Audited:** 2026-12-12 (autonomous session; Carlos asleep)
**Verdict:** conditionally acceptable → acceptable with the upgrades below (applied)

## 1. Executive Verdict
Conditionally acceptable. The plan correctly places all device contact behind a human-action checkpoint and limits Claude to mock-mode runs. Four gaps were found:
- "two places" could be satisfied by two folders on one disk;
- the Unbricker's default relative `logs/` and `backups/` folders could land in the repository when run from its cwd;
- a failed session could be left looking like a good backup;
- there was no machine-readable trail of what the wrapper ran.

## 2. What Is Solid
- **Hard allowlist built inside the wrapper.** The wrapper never forwards free-form arguments. This is the right control for a tool that also knows `full-restore`.
- **Read-only identity check.** The identity query happens before the typed confirmation, so V15/V16 can be learned without entering ROM mode.
- **Dumps never handled by Claude.** Evidence holds hashes and identifiers only.

## 3. Gaps
1. Both backup copies could sit on the same physical device, defeating "two places".
2. The Unbricker writes `logs/` and `backups/` relative to cwd. Run from the repo, a dump could land there; it would be git-ignored (`*.bin`), but the log would not.
3. A partially failed session folder is indistinguishable from a good one.
4. There is no record of the exact argv and checks per run.
5. Synced cloud folders (OneDrive and others) would silently publish per-unit factory data.
6. The runbook does not state that the loader goes into RAM, which matters for the "nothing written" claim.

## 4. Upgrades Applied
| # | Class | Finding | Change |
|---|---|---|---|
| 1 | Must-have | Same-device copies | AC-3: refuse equal `st_dev` unless `--same-device-ok` (logged as risk) |
| 2 | Must-have | Unbricker cwd artefacts in repo | Task 1: cwd = session folder, explicit `--log-dir` |
| 3 | Must-have | Failed session looks good | Task 1: `OK` marker only after all checks; otherwise `-FAILED` and exit ≠ 0 |
| 4 | Strongly rec. | Synced folders | AC-3: refuse known sync roots |
| 5 | Strongly rec. | Audit trail | Task 1: `wrapper.json` per session |
| 6 | Strongly rec. | RAM loader not disclosed | Boundaries + runbook statement |

Deferred:
- **Encryption of the dump at rest.** It is private hardware data, not a credential; Carlos decides.
- **Checksumming jl-uboot-tool itself.** The Unbricker pins it by commit; that is enough for a read-only path.

## 5. Audit Readiness
After the upgrades, each real backup leaves `wrapper.json`, `backup.json` and `SHA256SUMS` in two places. Claude's part is fully verifiable in mock mode. Carlos owns the device step.

## 6. Release Bar
Must be true: mock tests green, including failure paths; the allowlist proven by tests; the runbook reviewed by Carlos before he runs it. Remaining risk: an unreliable USB link. It is detected by the double read, so the cost is only a retry.

**Summary:** 3 must-have + 3 strongly-recommended applied; 2 deferred. Plan ready for Carlos's approval.
