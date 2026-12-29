Xiegu X6100 simulator for Windows
=================================

The X6100 accessibility firmware's GUI, running on your PC with its own
speech, a simulated receiver (band noise, FT8 stations the FT8 app decodes,
CW stations, talkers, WWV) and your keyboard as the radio's controls. It
runs in WSL2, Windows' built-in Linux; its window and sound come through
to Windows by themselves.

Installing
----------
Easiest: run "Get X6100 Simulator.cmd" from the same release page instead.
It does all of this, WSL2 included, and starts the simulator.

1. You need WSL2 (Windows 11, or Windows 10 with the current WSL). If you
   don't have it: open PowerShell as administrator, run   wsl --install
   and restart when it asks. You don't need to set up a Linux distribution.
2. Unzip this download to a folder of its own.
3. Run Install.cmd in that folder. It imports the simulator as a WSL
   distribution named X6100Sim and adds "X6100 Simulator" to the Start menu
   and the desktop.

To update, unzip a newer download and run its Install.cmd: your settings
and logs are kept. To remove it: Install.cmd -Uninstall

Running
-------
Start "X6100 Simulator" from the Start menu or the desktop, or run
X6100 Simulator.cmd. A console window opens with the simulator's window.
The firmware speaks for itself through your PC's sound, and every phrase
is also written in the console, which NVDA reads as usual (NVDA can't read
the simulator's window itself: it is a Linux window).

Options, after the command:  --scale 2  (a bigger window, for videos),
--reset (default settings), --network (share the PC's network, for
network CAT with wfview and the like).

Keys
----
Hold Alt with these for the radio's controls:
  Up and Down arrows: main tuning knob (Shift: ten steps). Mouse wheel too.
  Left and Right arrows: VOL knob. Home: press VOL.
  Page Up and Page Down: MFK knob. End: press MFK.
  G GEN, A APP, K KEY, M MSG, D DFN, L DFL, 1 to 5 F1 to F5, Z LOCK, P POWER.
  T PTT, comma and period band down and up, Q AM/FM, C CW, S SSB, B A/B,
  R PRE, U ATU, V V/M, N AGC, F FST.
  H: speaks this list.
Holding a key holds the button, so long presses work. Keys without Alt are
a USB keyboard plugged into the radio.

More: SIMULATOR.md in the source repository.
