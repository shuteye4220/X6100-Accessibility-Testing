@echo off
rem Starts the X6100 simulator; any options are passed on (e.g. --scale 2).
wsl.exe -d X6100Sim --cd ~ -- x6100-sim %*
