@echo off
rem Installs or updates the X6100 simulator (see README-Windows.txt).
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0Install-X6100Sim.ps1" %*
pause
