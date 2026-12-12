# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - read-only hardware-key test on Windows (docs/RECOVERY.md, Hardware key).
#
# Needs: a Raspberry Pi Pico already running the official FM-1 Transporter UF2 v0.1.0,
# wired to the FM-1 (GP0=D+, GP1=D-, GND; VBUS NOT connected), the FM-1 switched on.
# No administrator rights needed. Run:
#   powershell -ExecutionPolicy Bypass -File pico_readonly.ps1
#
# It only ever runs these fm1t.py commands: status, info, dump. Never write,
# selftest-write, ramrun, runapp, rekey or uboot. Everything is logged to
# <Base>\scripts\pico-run.log. The FM-1 ends in ROM boot mode: switch it off and on.
param(
  [string]$Base   = "$env:USERPROFILE\npiq-private",
  [string]$Ref    = "",          # cable dump; default: newest verified backup in <Base>\backups
  [string]$Port   = ""           # COMn; default: probe the Pico's serial ports
)
$ErrorActionPreference = "Continue"
$py     = "$Base\venv\Scripts\python.exe"
$fm1t   = "$Base\tools\FM-1-transporter\tools\fm1t.py"
$loader = "$Base\pico\wl82loader.bin"
$wrap   = Join-Path $PSScriptRoot "backup_unit.py"
$log    = "$Base\scripts\pico-run.log"
$FM1T_SHA   = "89f7cf4ed9ff829a4b17289f609d3c18db50ba9759b0c86ecff265af3d12a596"   # commit 14fd4dfe
$LOADER_SHA = "d41da6126760c9d66660bcc0cac8d27d221806c5e369a8036921efe68dca5376"

function Run-Fm1t([string[]]$a) {
  $out = & $py $fm1t @a 2>&1 | ForEach-Object { "$_" }
  $out | ForEach-Object { Write-Host "  $_" }
  return @{ rc = $LASTEXITCODE; out = $out }
}

New-Item -ItemType Directory -Force "$Base\scripts" | Out-Null
Start-Transcript -Path $log -Force | Out-Null
try {
  Write-Output "=== checks ==="
  foreach ($f in @(@($fm1t, $FM1T_SHA), @($loader, $LOADER_SHA))) {
    if (-not (Test-Path $f[0])) { throw "missing $($f[0])" }
    $h = (Get-FileHash $f[0] -Algorithm SHA256).Hash.ToLower()
    if ($h -ne $f[1]) { throw "sha256 mismatch for $($f[0]): $h" }
    Write-Output "ok  $($f[0])"
  }
  if (-not $Ref) {
    $ok = Get-ChildItem "$Base\backups" -Directory -Filter "fm1-recovery-*" |
          Where-Object { $_.Name -notlike "*-FAILED" -and (Test-Path "$($_.FullName)\OK") } |
          Sort-Object Name | Select-Object -Last 1
    if (-not $ok) { throw "no verified cable backup in $Base\backups; pass -Ref" }
    $Ref = "$($ok.FullName)\full-flash-before.bin"
  }
  Write-Output "ref $Ref"

  Write-Output "=== 1: find the Transporter (status only) ==="
  $ports = @()
  if ($Port) { $ports = @($Port) } else {
    $ports = Get-CimInstance Win32_PnPEntity |
             Where-Object { $_.PNPDeviceID -like "USB\VID_2E8A*" -and $_.Name -match "\((COM\d+)\)" } |
             ForEach-Object { if ($_.Name -match "\((COM\d+)\)") { $Matches[1] } }
  }
  if (-not $ports) { throw "no Raspberry Pi serial port (VID 2E8A) found: is the Pico plugged in and running the Transporter UF2?" }
  $found = $null
  foreach ($p in $ports) {
    Write-Output "trying $p"
    $r = Run-Fm1t @("--port", $p, "status")
    if ($r.rc -eq 0 -and ($r.out -join " ") -match "OK ") { $found = $p; $st = ($r.out -join " "); break }
  }
  if (-not $found) { throw "no Transporter data port answered" }
  Write-Output "Transporter on $found"
  if ($st -match "uboot=0" -and $st -match "v15=0") {
    throw "status shows uboot=0 v15=0: the Pico does not see the FM-1 firmware. Check it is on and the wiring (D+/D- swapped?). STOP; see RECOVERY.md (rekey path)."
  }

  Write-Output "=== 2: info (soft key if needed, loader to RAM, IDs) ==="
  $r = Run-Fm1t @("--port", $found, "--loader", $loader, "info")
  $line = $r.out | Where-Object { $_ -match "^OK .*key=" } | Select-Object -First 1
  if ($r.rc -ne 0 -or -not $line) { throw "info failed. STOP: no dump. Switch the FM-1 off and paste this log." }
  if ($line -notmatch "key=980F" -or $line -notmatch "id=B36014") {
    throw "unexpected IDs ($line); expected key=980F id=B36014. STOP: no dump. Switch the FM-1 off."
  }
  Write-Output "IDs ok (the 'NO' line above is expected: fm1t.py only knows flash 856014)"

  Write-Output "=== 3: dump (read only) ==="
  $dir = "$Base\backups\pico-" + (Get-Date -Format "yyyyMMdd-HHmmss")
  New-Item -ItemType Directory -Force $dir | Out-Null
  $out = "$dir\pico-dump.bin"
  $r = Run-Fm1t @("--port", $found, "--loader", $loader, "dump", $out, "--compare", $Ref)
  Write-Output "dump exit $($r.rc)"
  if (-not (Test-Path $out)) { throw "no dump file written (fm1t saves nothing on a CRC error)" }

  Write-Output "=== 4: compare with the cable dump ==="
  & $py $wrap compare $Ref $out 2>&1 | ForEach-Object { "$_" }
  Write-Output "compare exit $LASTEXITCODE"
  Write-Output "pico dump sha256 $((Get-FileHash $out -Algorithm SHA256).Hash.ToLower())"
  Write-Output "This dump is private: never commit, upload or restore it to another unit."
} catch {
  Write-Output "STOPPED: $_"
} finally {
  Write-Output "Now switch the FM-1 off, wait 5 s, and switch it on."
  Stop-Transcript | Out-Null
}
