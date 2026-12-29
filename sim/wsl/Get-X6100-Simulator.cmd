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
#=== Get-X6100Sim.ps1 ===
<#
.SYNOPSIS
    Sets up everything the Xiegu X6100 simulator needs on Windows,
    downloads the latest simulator and starts it.

.DESCRIPTION
    1. Installs or updates WSL2 (Windows' built-in Linux), with WSLg for
       the simulator's window and sound, if needed. That part asks for
       administrator rights, and the first time it may need a restart:
       this script then carries on by itself when you sign back in.
    2. Downloads the latest simulator build from GitHub (the
       simulator-latest release) and checks it against GitHub's SHA-256.
    3. Installs or updates it as the WSL distribution "X6100Sim", keeping
       your simulator settings, with "X6100 Simulator" shortcuts in the
       Start menu and on the desktop.
    4. Starts the simulator.

    Run it again any time: it only downloads when there's a newer build,
    and otherwise just starts the simulator. If GitHub can't be reached
    (offline), it starts the simulator you already have.

.PARAMETER Force
    Download and reinstall even if the installed build is the latest.

.PARAMETER NoLaunch
    Set up and install, but don't start the simulator.

.EXAMPLE
    .\Get-X6100Sim.ps1
#>
param(
    [switch]$Force,
    [switch]$NoLaunch,
    [string]$Repo = "shuteye4220/X6100-Accessibility-Testing",
    [string]$Tag = "simulator-latest",
    # Internal: the elevated step that installs WSL.
    [switch]$ElevatedSetup,
    [string]$Marker,
    # Internal: started again after the restart.
    [switch]$Resumed
)

$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"   # Invoke-WebRequest's progress bar is very slow
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12

$Distro    = "X6100Sim"
$AssetName = "X6100-Simulator-Windows.zip"
$DistroDir = Join-Path $env:LOCALAPPDATA "X6100Sim"           # the distribution's disk
$Work      = Join-Path $env:LOCALAPPDATA "X6100Sim-setup"
$Installed = Join-Path $Work "installed-release.txt"
$Wsl       = Join-Path $env:WINDIR "System32\wsl.exe"
$RunOnceKey = "HKCU:\Software\Microsoft\Windows\CurrentVersion\RunOnce"

function Say([string]$text) { Write-Host $text }

function Fail([string]$text) {
    Say ""
    Say "Stopped: $text"
    exit 1
}

# ---------------------------------------------------------------------
# The elevated step: turn on the Windows features WSL2 needs and install
# the current WSL (which includes WSLg). Writes "restart" to the marker
# file if Windows must restart before WSL can run.
# ---------------------------------------------------------------------
if ($ElevatedSetup) {
    try {
        $needRestart = $false
        foreach ($feature in "Microsoft-Windows-Subsystem-Linux", "VirtualMachinePlatform") {
            $state = (Get-WindowsOptionalFeature -Online -FeatureName $feature).State
            if ($state -ne "Enabled") {
                Write-Host "Turning on $feature..."
                $r = Enable-WindowsOptionalFeature -Online -FeatureName $feature -All -NoRestart
                if ($r.RestartNeeded) { $needRestart = $true }
            }
        }
        Write-Host "Installing the current WSL..."
        & $Wsl --install --no-distribution
        & $Wsl --update
        Set-Content -LiteralPath $Marker -Value ($(if ($needRestart) { "restart" } else { "ok" }))
    } catch {
        Set-Content -LiteralPath $Marker -Value "error: $($_.Exception.Message)"
    }
    exit 0
}

# ---------------------------------------------------------------------
# 1. WSL2
# ---------------------------------------------------------------------

New-Item -ItemType Directory -Force -Path $Work | Out-Null

if ($Resumed) {
    Say "Welcome back. Carrying on with the X6100 simulator setup."
}

$build = [Environment]::OSVersion.Version.Build
if ($build -lt 19044) {
    Fail "this needs Windows 11, or Windows 10 version 21H2 or newer, for WSL's window and sound support."
}

# The current WSL answers --version; the old one built into Windows (no
# window or sound support) doesn't.
function Test-ModernWsl {
    if (-not (Test-Path $Wsl)) { return $false }
    & $Wsl --version *> $null
    return ($LASTEXITCODE -eq 0)
}

if (-not (Test-ModernWsl)) {
    Say "Step 1 of 4: installing WSL2. Windows will ask for administrator permission."
    $marker = Join-Path $Work "wsl-setup-result.txt"
    Remove-Item -Force -ErrorAction SilentlyContinue $marker
    try {
        Start-Process -FilePath "powershell.exe" -Verb RunAs -Wait -ArgumentList @(
            "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", "`"$PSCommandPath`"",
            "-ElevatedSetup", "-Marker", "`"$marker`"")
    } catch {
        Fail "administrator permission wasn't given, so WSL couldn't be installed. Run this again and choose Yes."
    }
    $result = if (Test-Path $marker) { (Get-Content -LiteralPath $marker -Raw).Trim() } else { "error: no result" }

    if ($result -like "error:*") {
        Fail "installing WSL went wrong ($($result.Substring(7))). You can also run 'wsl --install' in PowerShell as administrator, restart, and run this again."
    }

    if ($result -eq "restart" -or -not (Test-ModernWsl)) {
        # Carry on after the restart: a copy of this script, run once at sign-in.
        $copy = Join-Path $Work "Get-X6100Sim.ps1"
        if ($PSCommandPath -ne $copy) { Copy-Item -Force -LiteralPath $PSCommandPath -Destination $copy }
        $resume = "powershell.exe -NoProfile -ExecutionPolicy Bypass -File `"$copy`" -Resumed"
        if ($NoLaunch) { $resume += " -NoLaunch" }
        if ($Force) { $resume += " -Force" }
        New-Item -Force -Path $RunOnceKey | Out-Null
        Set-ItemProperty -Path $RunOnceKey -Name "X6100SimSetup" -Value $resume

        Say ""
        Say "WSL2 is installed, and Windows needs to restart before it can be used."
        Say "After the restart, sign in and this setup carries on by itself."
        Say "Save your work in other programs first."
        $answer = Read-Host "Restart now? Type Y and press Enter to restart, or just Enter to restart later yourself"
        if ($answer -match '^[Yy]') { Restart-Computer -Force }
        exit 0
    }
} else {
    Say "Step 1 of 4: WSL2 is already installed. Checking for WSL updates (Windows may ask for permission)."
    & $Wsl --update *> $null   # harmless if it's current, or if it wants admin rights
}

# ---------------------------------------------------------------------
# 2. The latest simulator build
# ---------------------------------------------------------------------

# Whether the simulator is installed already: if GitHub can't be reached
# (offline, or GitHub down), that one is started instead.
$distroThere = (& { $old = [Console]::OutputEncoding
                    try { [Console]::OutputEncoding = [Text.Encoding]::Unicode; & $Wsl --list --quiet 2>$null }
                    finally { [Console]::OutputEncoding = $old } }) |
               ForEach-Object { ($_ -replace "`0", "").Trim() } | Where-Object { $_ -eq $Distro }

# Downloads, checks and installs the latest build when there's a newer one.
# Returns $null when done (or nothing to do), or why it couldn't update.
function Update-Simulator {
    Say "Step 2 of 4: checking for the latest simulator build."
    try {
        $release = Invoke-RestMethod -UseBasicParsing -Headers @{ "User-Agent" = "X6100Sim-setup" } `
            -Uri "https://api.github.com/repos/$Repo/releases/tags/$Tag"
    } catch {
        return "couldn't reach GitHub ($($_.Exception.Message))"
    }
    $asset = $release.assets | Where-Object { $_.name -eq $AssetName } | Select-Object -First 1
    if (-not $asset) { return "the $Tag release has no $AssetName" }

    # Each build replaces the file, so a new id; the size and checksum to be sure.
    $stamp = "$($asset.id) $($asset.size) $($asset.digest)"
    $current = (Test-Path $Installed) -and ((Get-Content -LiteralPath $Installed -Raw).Trim() -eq $stamp)
    if ($distroThere -and $current -and -not $Force) {
        Say "Step 3 of 4: you already have the latest build. Nothing to download."
        return $null
    }

    $zip = Join-Path $Work $AssetName
    $mb = [math]::Round($asset.size / 1MB)
    Say "Downloading the simulator: $mb MB. This can take a few minutes."
    Remove-Item -Force -ErrorAction SilentlyContinue $zip
    $curl = Join-Path $env:WINDIR "System32\curl.exe"
    if (Test-Path $curl) {
        & $curl --location --fail --silent --show-error --retry 3 --output $zip $asset.browser_download_url | Out-Host
        if ($LASTEXITCODE -ne 0) {
            Remove-Item -Force -ErrorAction SilentlyContinue $zip
            return "the download failed (curl code $LASTEXITCODE)"
        }
    } else {
        try {
            Invoke-WebRequest -UseBasicParsing -Uri $asset.browser_download_url -OutFile $zip
        } catch {
            Remove-Item -Force -ErrorAction SilentlyContinue $zip
            return "the download failed ($($_.Exception.Message))"
        }
    }

    # GitHub publishes each file's SHA-256: make sure this is that file.
    if ($asset.digest -and $asset.digest -like "sha256:*") {
        $want = $asset.digest.Substring(7).ToLowerInvariant()
        $got = (Get-FileHash -Algorithm SHA256 -LiteralPath $zip).Hash.ToLowerInvariant()
        if ($got -ne $want) {
            Remove-Item -Force $zip
            return "the download doesn't match GitHub's checksum, so it was deleted"
        }
        Say "Download checked."
    }

    # -----------------------------------------------------------------
    # 3. Install (or update, keeping settings) with the package's installer
    # -----------------------------------------------------------------
    Say "Step 3 of 4: installing the simulator. This takes a minute or two."
    $unpacked = Join-Path $Work "package"
    if (Test-Path $unpacked) { Remove-Item -Recurse -Force -LiteralPath $unpacked }
    Expand-Archive -LiteralPath $zip -DestinationPath $unpacked
    $installer = Join-Path $unpacked "Install-X6100Sim.ps1"
    if (-not (Test-Path $installer)) { Fail "the download has no Install-X6100Sim.ps1." }

    # (To the console, not into this function's result.)
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $installer -Name $Distro -InstallDir $DistroDir | Out-Host
    if ($LASTEXITCODE -ne 0) {
        Fail "installing it didn't work; the reason is just above. (Only if WSL's message there says virtualization isn't enabled: turn on SVM or VT-x in your PC's firmware settings.)"
    }

    Set-Content -LiteralPath $Installed -Value $stamp
    # The distribution is imported; the download isn't needed any more.
    Remove-Item -Recurse -Force -LiteralPath $unpacked
    Remove-Item -Force -LiteralPath $zip
    return $null
}

$problem = Update-Simulator
if ($problem) {
    if ($distroThere) {
        Say "Couldn't update: $problem. Starting the simulator you already have."
    } else {
        Fail "$problem. Check your internet connection and run this again."
    }
}

# ---------------------------------------------------------------------
# 4. Start it
# ---------------------------------------------------------------------

if ($NoLaunch) {
    Say "Step 4 of 4: all set. Start it from the Start menu: X6100 Simulator."
    exit 0
}

Say "Step 4 of 4: starting the simulator. It opens in its own console window,"
Say "which shows everything the radio says. Close the simulator's window to stop it."
$shortcut = Join-Path ([Environment]::GetFolderPath("Programs")) "X6100 Simulator.lnk"
if (Test-Path $shortcut) {
    Start-Process -FilePath $shortcut
} else {
    Start-Process -FilePath $Wsl -ArgumentList "-d", $Distro, "--cd", "~", "--", "x6100-sim"
}
