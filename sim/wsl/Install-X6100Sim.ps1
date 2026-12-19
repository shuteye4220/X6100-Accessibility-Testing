<#
.SYNOPSIS
    Installs (or updates) the Xiegu X6100 simulator as a WSL2 distribution.

.DESCRIPTION
    Imports x6100-sim-wsl.tar.gz, from the same folder as this script, as
    the WSL distribution "X6100Sim", and adds "X6100 Simulator" shortcuts
    to the Start menu and the desktop. Run again with a newer download to
    update: your simulator settings and logs are kept.

    Needs WSL2 with WSLg (Windows 11, or Windows 10 with the current WSL).
    If WSL isn't installed: run "wsl --install" in PowerShell as
    administrator and restart, then run this again.

.EXAMPLE
    .\Install-X6100Sim.ps1
.EXAMPLE
    .\Install-X6100Sim.ps1 -Uninstall
#>
param(
    [string]$Name = "X6100Sim",
    [string]$InstallDir = (Join-Path $env:LOCALAPPDATA "X6100Sim"),
    [string]$Image = (Join-Path $PSScriptRoot "x6100-sim-wsl.tar.gz"),
    [switch]$Uninstall
)

$ErrorActionPreference = "Stop"

function Say([string]$text) { Write-Host $text }

$wsl = Join-Path $env:WINDIR "System32\wsl.exe"
if (-not (Test-Path $wsl)) {
    Say "WSL isn't installed. In PowerShell as administrator run: wsl --install"
    Say "Restart when it asks, then run this installer again."
    exit 1
}

# wsl.exe writes its lists in UTF-16.
function Get-Distros {
    $old = [Console]::OutputEncoding
    try {
        [Console]::OutputEncoding = [System.Text.Encoding]::Unicode
        $list = & $wsl --list --quiet 2>$null
    } finally {
        [Console]::OutputEncoding = $old
    }
    return @($list | ForEach-Object { ($_ -replace "`0", "").Trim() } | Where-Object { $_ })
}

$shortcutName = "X6100 Simulator.lnk"
$startMenu = Join-Path ([Environment]::GetFolderPath("Programs")) $shortcutName
$desktop = Join-Path ([Environment]::GetFolderPath("Desktop")) $shortcutName

if ($Uninstall) {
    if ((Get-Distros) -contains $Name) {
        Say "Removing the $Name distribution, with its settings and logs."
        & $wsl --unregister $Name | Out-Null
    }
    Remove-Item -Force -ErrorAction SilentlyContinue $startMenu, $desktop
    Say "The X6100 simulator is uninstalled."
    exit 0
}

if (-not (Test-Path $Image)) {
    Say "Can't find $Image. Keep this script in the folder you unzipped the download to."
    exit 1
}

# Updating: keep the simulated SD card (settings, logs, recordings, QSO log).
$backup = $null
if ((Get-Distros) -contains $Name) {
    Say "Updating the existing $Name. Saving your simulator settings first."
    $backup = Join-Path $env:TEMP "x6100-sim-settings.tgz"
    Remove-Item -Force -ErrorAction SilentlyContinue $backup
    $wslBackup = (& $wsl -d $Name -- wslpath -a "$backup").Trim()
    & $wsl -d $Name -- pkill -TERM -x x6100_gui
    Start-Sleep -Seconds 1
    & $wsl -d $Name -- test -d /root/.local/share/x6100-sim
    if ($LASTEXITCODE -eq 0) {
        & $wsl -d $Name -- tar -C /root/.local/share --exclude=x6100-sim/sd/wslg -czf $wslBackup x6100-sim
    }
    & $wsl --terminate $Name | Out-Null
    & $wsl --unregister $Name | Out-Null
}

Say "Installing the X6100 simulator. This takes a minute or two."
New-Item -ItemType Directory -Force -Path $InstallDir | Out-Null
& $wsl --import $Name $InstallDir $Image --version 2
if ($LASTEXITCODE -ne 0) {
    Say "wsl --import failed (code $LASTEXITCODE)."
    exit 1
}

if ($backup -and (Test-Path $backup)) {
    $wslBackup = (& $wsl -d $Name -- wslpath -a "$backup").Trim()
    & $wsl -d $Name -- mkdir -p /root/.local/share
    & $wsl -d $Name -- tar -C /root/.local/share -xzf $wslBackup
    Remove-Item -Force $backup
    Say "Your simulator settings are back."
}

# Shortcuts: wsl.exe runs the launcher; its console window shows what the
# simulator says, for your screen reader.
$shell = New-Object -ComObject WScript.Shell
foreach ($path in @($startMenu, $desktop)) {
    $lnk = $shell.CreateShortcut($path)
    $lnk.TargetPath = $wsl
    $lnk.Arguments = "-d $Name --cd ~ -- x6100-sim"
    $lnk.Description = "Xiegu X6100 simulator (accessibility firmware)"
    $lnk.WorkingDirectory = $env:USERPROFILE
    $lnk.Save()
}

Say ""
Say "Done. Start it from the Start menu or the desktop: X6100 Simulator."
Say "Or from a command prompt: wsl -d $Name -- x6100-sim   (add --scale 2 for a bigger window)"
