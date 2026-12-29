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
# Saved next to the distribution, not in TEMP, and only deleted once it's
# back in: if an update fails halfway, the next run puts it back.
$backup = Join-Path $env:LOCALAPPDATA "X6100Sim-settings.tgz"

# The distribution's path for a Windows file: C:\Users\... -> /mnt/c/Users/...
# (WSL's default drive mounts). Worked out here rather than by asking
# wslpath, because a command line through wsl.exe goes through a Linux
# shell, which eats backslashes.
function ConvertTo-WslPath([string]$path) {
    $full = [IO.Path]::GetFullPath($path)
    if ($full -notmatch '^([A-Za-z]):\\(.*)$') {
        throw "can't make a WSL path of $full (it must be on a drive letter)"
    }
    return "/mnt/" + $Matches[1].ToLowerInvariant() + "/" + ($Matches[2] -replace '\\', '/')
}

if ((Get-Distros) -contains $Name) {
    Say "Updating the existing $Name. Saving your simulator settings first."
    $wslBackup = ConvertTo-WslPath $backup
    # --exec: run these directly, with no Linux shell in between.
    # The GUI (the firmware's, under QEMU) saves its settings on SIGTERM.
    & $wsl -d $Name --exec pkill -TERM -f "^/[.]x6100-sim/qemu-arm"
    Start-Sleep -Seconds 1
    & $wsl -d $Name --exec test -d /root/.local/share/x6100-sim
    if ($LASTEXITCODE -eq 0) {
        Remove-Item -Force -ErrorAction SilentlyContinue $backup
        # Settings, logs and downloaded firmware images; not the unpacked
        # images (made again from the downloads) or the old wslg folder.
        & $wsl -d $Name --exec tar -C /root/.local/share --exclude=x6100-sim/sd/wslg `
            --exclude="x6100-sim/firmware/????????????????" --exclude=x6100-sim/firmware/current `
            --exclude="x6100-sim/firmware/.unpack.*" -czf $wslBackup x6100-sim
        if ($LASTEXITCODE -ne 0 -or -not (Test-Path $backup)) {
            Say "Couldn't save your simulator settings (tar code $LASTEXITCODE), so the installed"
            Say "simulator was left as it is. Nothing was changed."
            exit 1
        }
    }
    & $wsl --terminate $Name | Out-Null
    & $wsl --unregister $Name | Out-Null
}

Say "Installing the X6100 simulator. This takes a minute or two."
New-Item -ItemType Directory -Force -Path $InstallDir | Out-Null
& $wsl --import $Name $InstallDir $Image --version 2
if ($LASTEXITCODE -ne 0) {
    Say "wsl --import failed (code $LASTEXITCODE)."
    if (Test-Path $backup) {
        Say "Your simulator settings are kept in $backup; running this again puts them back."
    }
    exit 1
}

if (Test-Path $backup) {
    $wslBackup = ConvertTo-WslPath $backup
    & $wsl -d $Name --exec mkdir -p /root/.local/share
    & $wsl -d $Name --exec tar -C /root/.local/share -xzf $wslBackup
    if ($LASTEXITCODE -eq 0) {
        Remove-Item -Force $backup
        Say "Your simulator settings are back."
    } else {
        Say "Couldn't put your simulator settings back (tar code $LASTEXITCODE); they're kept in $backup."
    }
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
