#!/usr/bin/env bash
#
# Builds "Get-X6100-Simulator.cmd": one file to download and run on
# Windows. It is a batch file with Get-X6100Sim.ps1 carried after its
# last line; the batch part writes that out to the user's
# %LOCALAPPDATA%\X6100Sim-setup and runs it.
#
# Usage: sim/wsl/make-setup-cmd.sh [OUTPUT]

set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
OUT="${1:-$HERE/Get-X6100-Simulator.cmd}"

{
cat <<'BAT'
@echo off
rem Xiegu X6100 simulator for Windows: installs WSL2 if needed, downloads
rem the latest simulator, installs it and starts it. Run it again to update.
rem The PowerShell script that does it is carried below the batch part.
setlocal
set "X6100_SETUP=%LOCALAPPDATA%\X6100Sim-setup"
set "X6100_SELF=%~f0"
if not exist "%X6100_SETUP%" mkdir "%X6100_SETUP%"
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "$t = [IO.File]::ReadAllText($env:X6100_SELF); $i = $t.IndexOf('#=' + '== Get-X6100Sim.ps1 ==='); if ($i -lt 0) { exit 1 }; [IO.File]::WriteAllText((Join-Path $env:X6100_SETUP 'Get-X6100Sim.ps1'), $t.Substring($i), (New-Object Text.UTF8Encoding $true))"
if errorlevel 1 (
    echo Couldn't unpack the setup script.
    pause
    exit /b 1
)
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%X6100_SETUP%\Get-X6100Sim.ps1" %*
if errorlevel 1 pause
exit /b
BAT
echo '#=== Get-X6100Sim.ps1 ==='
cat "$HERE/Get-X6100Sim.ps1"
} | sed 's/\r$//; s/$/\r/' > "$OUT"

echo "Made $OUT"
