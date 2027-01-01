Xiegu X6100 simulator for Windows
=================================

The X6100 accessibility firmware, running on your PC: the firmware's own
SD card image as released, with its speech, a simulated receiver and your
keyboard as the radio's controls. Each start, it fetches the newest
additions-NN firmware release by itself (once per release), so it always
shows the latest firmware. It runs in WSL2, Windows' built-in Linux; its
window and sound come through to Windows by themselves.

On the air, repeating every minute: FT8 QSOs on 14.074, 7.074 and the other
usual FT8 frequencies, FT4 on 14.080 and 7.0475, FT2 on 14.084 and 7.062,
JS8 on 14.078, 7.078 and 3.578, PSK31 on 14.070 and 7.040, Olivia 32/1000
on 14.071 and 7.071, JTTY on 14.090 and 21.090, an RTTY CQ at 5 s past each
minute (dial 14.087 or 7.043, USB), a NAVTEX forecast on 518 and 4209.5
kHz, a DSC test call on 8414.5 and 2187.5 kHz, and an SSTV test card
(Robot 36) on 14.230, 21.340 and 28.680 USB. Every two minutes: WSPR and
FST4W on 14.0956, 7.0386 and 10.1387, and a WeFax test chart on 7880.0 and
9110.0 kHz. Also CW stations, talkers, a beacon on 14.100 and WWV.

Installing
----------
Easiest: run "Get-X6100-Simulator.cmd" from the same release page instead.
It does all of this, WSL2 included, and starts the simulator.

1. You need WSL2 (Windows 11, or Windows 10 with the current WSL). If you
   don't have it: open PowerShell as administrator, run   wsl --install
   and restart when it asks. You don't need to set up a Linux distribution.
2. Unzip this download to a folder of its own.
3. Run Install.cmd in that folder. It imports the simulator as a WSL
   distribution named X6100Sim and adds "X6100 Simulator" to the Start menu
   and the desktop.

To update, unzip a newer download and run its Install.cmd: your settings,
logs and downloaded firmware are kept. To remove it: Install.cmd -Uninstall

Running
-------
Start "X6100 Simulator" from the Start menu or the desktop, or run
X6100 Simulator.cmd. A console window opens with the simulator's window.
The first start downloads the firmware (about 190 MB) and unpacks it,
which takes a minute or two. The firmware speaks through your PC's sound.
The console shows the simulator's messages, which NVDA reads as usual
(NVDA can't read the simulator's window itself: it is a Linux window).

Options, after the command:
  --firmware TAG   a particular release, e.g. --firmware espeak-59
  --firmware FILE  an image of your own (sdcard.img or sdcard.img.zip;
                   a Windows file is under /mnt/c/..., e.g.
                   /mnt/c/Users/you/Downloads/sdcard.img.zip)
  --offline        don't look for a newer release
  --scale 2        a bigger window, for videos
  --reset          default settings
  --network        share the PC's network, for network CAT with wfview
                   and the like

To close it: close its window, press Ctrl+C in the console, or hold Alt+P
(power off). It saves its settings first.

Keys
----
Hold Alt with these for the radio's controls:
  Up and Down arrows: main tuning knob (Shift: ten steps). Mouse wheel too.
  Left and Right arrows: VOL knob. Home: press VOL.
  Page Up and Page Down: MFK knob. End: press MFK.
  G GEN, A APP, K KEY, M MSG, D DFN, L DFL, Z LOCK, P POWER.
  1 to 5: F1 to F5, the buttons under the screen (F1 is the page button).
  T PTT, comma and period band down and up, Q AM/FM, C CW, S SSB, B A/B,
  R PRE, U ATU, V V/M, N AGC, F FST.
  H: shows this list in the console.
Holding a key holds the button, so long presses work. Keys without Alt are
a USB keyboard plugged into the radio, with the firmware's screen reader
keys (hold Caps Lock or Insert with S for status, F1 for help). On the main
screen, the keyboard's F key lets you type a frequency in MHz (the SSTV app
doesn't tune by itself: 14.230 for its pictures).

More: SIMULATOR.md in the source repository.
