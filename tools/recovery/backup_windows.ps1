# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - one-click cable backup on Windows (docs/RECOVERY.md steps 2-3). Read-only.
#
# Run from an elevated PowerShell (or right-click > Run with PowerShell as administrator):
#   powershell -ExecutionPolicy Bypass -File backup_windows.ps1 -Secondary E:\fm1-backups
#
# It sends the ROM boot soft key (nothing written; switching the FM-1 off and on undoes it),
# then runs backup_unit.py backup. Everything is logged to <Base>\scripts\backup-run.log.
param(
  [string]$Base      = "$env:USERPROFILE\npiq-private",
  [string]$Primary   = "$env:USERPROFILE\npiq-private\backups",
  [Parameter(Mandatory = $true)][string]$Secondary,
  [string]$Package   = "$env:USERPROFILE\npiq-private\FM-1.fwsc",  # skipped if missing
  # Wait after the ROM boot disk appears, before the loader starts, so Windows finishes
  # probing the new disk (AutoPlay, "format disk" prompt, antivirus) first. Two runs on
  # 2026-12-12 dropped (WinError 31) about 3 s after the disk appeared.
  [int]$SettleSeconds = 20
)
$ErrorActionPreference = "Continue"
$py   = "$Base\venv\Scripts\python.exe"
$unb  = "$Base\tools\MvaveFM1Unbricker"
$wrap = Join-Path $PSScriptRoot "backup_unit.py"
$log  = "$Base\scripts\backup-run.log"
New-Item -ItemType Directory -Force "$Base\scripts", $Primary, $Secondary | Out-Null
Start-Transcript -Path $log -Force | Out-Null
try {
  Write-Output "=== step 2: soft key (ROM boot mode, nothing written) ==="
  Push-Location $unb
  & $py fm1_unbrick.py softkey --yes 2>&1 | ForEach-Object { "$_" }
  $rc = $LASTEXITCODE
  Pop-Location
  Write-Output "softkey exit $rc"
  if ($rc -ne 0) { throw "soft key failed; nothing was read or written" }

  Write-Output "Waiting $SettleSeconds s for Windows to settle. If it offers to format a disk, click Cancel."
  Start-Sleep -Seconds $SettleSeconds

  Write-Output "=== step 3: backup ==="
  $args3 = @($wrap, "backup", "--unbricker", $unb, "--primary", $Primary, "--secondary", $Secondary)
  if ($Package -and (Test-Path $Package)) { $args3 += @("--package", $Package) }
  & $py @args3 2>&1 | ForEach-Object { "$_" }
  Write-Output "backup exit $LASTEXITCODE"
  Write-Output "Now switch the FM-1 off, wait 5 s, and switch it on."
} finally {
  Stop-Transcript | Out-Null
  "DONE" | Out-File "$Base\scripts\backup-run.done"
}
