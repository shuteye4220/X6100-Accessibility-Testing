# Desktop simulator

Runs this firmware's GUI in a window on a PC, with its speech, so you can
show or test the accessibility work without the radio. It is the real GUI
code, built for x86 Linux. What the radio's hardware would do is stood in
for:

- **The BASE board** (`sim/mock/base_mock.c`): the GUI's settings land in
  the same registers they would on the radio (the Aether control library's
  own `control.c` is compiled unchanged on top of it). It sends the IQ
  sample flow of a patched BASE (R2RFE r13): band noise and simulated
  activity on the HF bands, including FT8 near the usual dial frequencies,
  CW stations calling CQ, SSB talkers, a beacon carrier on 14.100 and WWV
  on 5, 10 and 15 MHz. The spectrum, waterfall and S-meter are the
  firmware's own DSP working on that. PTT, the ATU (it tunes in 1.5 s and
  reports the SWR) and SWR scans behave plausibly, on a simulated antenna
  resonant mid-band.
- **Receiver audio**: the simulated BASE also demodulates those signals
  for the mode, filter and RF gain you set, with an AGC, and plays them at
  the VOL setting through your PC's sound (`sim/sim_audio.c`). The GUI
  gets the same audio as it would from the radio's codec, so its decoders
  work: the FT8 stations send real FT8 messages (CQs and QSOs between
  made-up calls like VE3SIM and G4SIM), which the FT8 app decodes and
  announces, and the CW decoder reads the CW stations. Tuning off a station
  changes its pitch, as on the air; on LSB and USB the wrong sideband is
  silent. CW keying gives a sidetone.
- **The screen, buttons and knobs** (`sim/sim_platform.c`): an SDL window,
  and your keyboard (see the keys below).
- **Speech** is the firmware's own RHVoice, through your PC's sound. Every
  phrase is also printed in the terminal as `x6100-sim speech: ...`.

Where to listen: FT8 on 14.074, 7.074 and the other usual FT8 frequencies
(or just open the FT8 app); CW on 14.0255, 14.0312, 7.030, 3.540 and
21.025; talkers on 14.205 and 14.230 (USB), 7.150, 7.188 and 3.750 (LSB);
WWV on 5, 10 and 15 MHz (AM).

Not simulated: RTTY stations, Wi-Fi, Bluetooth, GPS, USB CAT and BASE
firmware upgrades. Network CAT works with `--network` (see below).

Works on Linux (tested on Ubuntu 24.04; Arch should be the same) and on
Windows 10 or 11 through WSL2.

## Building

### Arch Linux

```sh
sudo pacman -S --needed base-devel git cmake scons autoconf sdl2 libnm dbus-glib \
    sqlite libpng gpsd libsndfile systemd-libs libpulse alsa-lib bluez-libs \
    libxkbcommon libdrm xkeyboard-config util-linux iproute2
```

liquid-dsp is only in the AUR; if you don't have it, the build script
builds it for you.

### Ubuntu or Debian (and WSL2)

```sh
sudo apt install build-essential git cmake scons autoconf pkg-config libsdl2-dev \
    libnm-dev libdbus-glib-1-dev libsqlite3-dev sqlite3 libpng-dev libgps-dev \
    libsndfile1-dev libudev-dev libpulse-dev libasound2-dev libbluetooth-dev \
    libxkbcommon-dev libdrm-dev libliquid-dev util-linux iproute2
```

### Windows

The easy way: a ready-made build. GitHub builds the simulator as a WSL2
distribution of its own each time this branch changes (the "Simulator for
Windows" workflow) and publishes it as the `simulator-latest` pre-release.

Easiest: download `Get-X6100-Simulator.cmd` from that release and run it.
It does everything: installs WSL2 if you don't have it (Windows asks for
administrator permission, and the first time it may need a restart, after
which it carries on by itself when you sign in), downloads the simulator
and checks it against GitHub's SHA-256, installs it as the WSL
distribution `X6100Sim` with "X6100 Simulator" in the Start menu and on
the desktop, and starts it. Run it again whenever you like: it updates
when there's a newer build, keeping your settings, and otherwise just
starts the simulator; offline, or if GitHub can't be reached, it starts
the one you have. Options: `-Force` (reinstall), `-NoLaunch`.

By hand instead:

1. If you don't have WSL2: in PowerShell as administrator run
   `wsl --install`, and restart when it asks. You don't need to set up a
   Linux distribution.
2. Download `X6100-Simulator-Windows.zip` from the same release, unzip it
   to a folder of its own, and run `Install.cmd` there.

To update, do the same with a newer download; your settings and logs are
kept. `Install.cmd -Uninstall` removes it. `README-Windows.txt` in the zip
has the keys.

(`Get-X6100-Simulator.cmd` is `sim/wsl/Get-X6100Sim.ps1` carried inside a
batch file, made by `sim/wsl/make-setup-cmd.sh`, so it's one file to
download that runs without changing PowerShell's script policy.)

To build it yourself instead: in PowerShell as administrator run
`wsl --install -d Ubuntu-24.04`, then in Ubuntu follow the Ubuntu steps
above and the build below. Work in your Ubuntu home folder (`~`), not
under `/mnt/c`: building there is much slower.

WSL2's built-in display and sound (WSLg) open the simulator's window on
your Windows desktop and play its speech through Windows. NVDA won't read
the window itself (it is a Linux window), but you don't need it to: the
firmware speaks for itself, and the speech is also written to the Ubuntu
terminal, which NVDA reads as usual.

### The build

```sh
git clone https://github.com/shuteye4220/X6100-Accessibility-Testing.git
cd X6100-Accessibility-Testing
git checkout desktop-simulator
./sim/build.sh
```

The first time, this takes several minutes: it builds RHVoice and ft8_lib
at the radio's versions (and liquid-dsp if needed) into `sim/.deps`, then
the simulator into `build-sim`. Nothing is installed system-wide. Run it
again after pulling changes; it only rebuilds what changed.

## Running

```sh
./sim/x6100-sim
```

Speech is on from the start (Settings > Voice: Always). Close the window,
or press Ctrl+C in the terminal, to stop; settings are kept for next time.

Options:

- `--scale 2`: a window twice the radio's 800 x 480 (1 to 4), sharper for
  video.
- `--network`: share the PC's network (see Sandbox below).
- `--reset`: start again from the default settings.

## Keys

Hold **Alt** with these for the radio's own controls:

- Main tuning knob: Up and Down arrows (with Shift, ten steps at a time).
  The mouse wheel turns it too.
- VOL knob: Left and Right arrows. Press it: Home.
- MFK knob: Page Up and Page Down. Press it: End.
- Front panel: G for GEN, A for APP, K for KEY, M for MSG, D for DFN,
  L for DFL, 1 to 5 for F1 to F5, Z for LOCK, P for POWER.
- Top: T for PTT, comma and period for band down and up, Q for AM/FM,
  C for CW, S for SSB, B for A/B, R for PRE, U for ATU, V for V/M,
  N for AGC, F for FST.
- H: the simulator speaks this list.

Holding a key is holding the button, so long presses work as on the radio
(hold Alt+U for a second to tune, for example). Holding an arrow keeps
turning its knob.

Keys without Alt are a USB keyboard plugged into the radio, so the
firmware's keyboard support works as it does with a real keyboard.

## Making a video

Record the window and your PC's sound with OBS Studio (on Windows, run
OBS on the Windows side and capture the simulator's window or the whole
display), or on Linux with ffmpeg:

```sh
ffmpeg -f x11grab -framerate 30 -video_size 1600x960 -i :0.0+X,Y \
    -f pulse -i default.monitor -c:v libx264 -preset veryfast -crf 20 \
    -c:a aac demo.mp4
```

(`--scale 2` gives the 1600 x 960 window; X,Y is where it is on screen.)

## Sandbox

The launcher runs the GUI in a small sandbox (user and mount namespaces;
no root needed), because the firmware does things on the radio that it
shouldn't on a PC:

- `/mnt`, the radio's SD card data partition (settings, logs, recordings,
  QSO log), is a folder of your own: `~/.local/share/x6100-sim/sd`.
- The system D-Bus is hidden, so the Wi-Fi and Bluetooth code can't reach
  your PC's NetworkManager or BlueZ.
- There is no network unless you pass `--network`. With it, the GUI
  listens on UDP ports 50001 to 50003 for network CAT (wfview and the like
  can connect to it) and sends FT8 decodes over UDP, as the radio does.
- The simulator build never touches your sound card's mixer, serial ports
  or other input devices, and powering off closes the simulator.

The simulator refuses to start outside the launcher. On Ubuntu 23.10 and
later (but not WSL), AppArmor stops ordinary programs from making user
namespaces; if the launcher says it couldn't make the sandbox, allow it
for this session with
`sudo sysctl kernel.apparmor_restrict_unprivileged_userns=0`.

## How it fits into the firmware

Everything is behind the `X6100_SIM` CMake option, off by default, so the
radio build is unchanged. The simulator's own code is in `sim/`. In `src/`
it changes only, under `#ifdef X6100_SIM`: where `main.c` gets its input
devices, the keyboard device (`keyboard.c`), the sound devices and mixer
(`audio.c`), the USB CAT port (`cat/cat.cpp`), the Bluetooth scripts
(`bt_ctl.c`), and the speech transcript (`voice.cpp`). The display is the
simulator's implementation of `lv_drivers/display/drm.h`, with the
same two planes and rotation as the radio.

The Windows package: `sim/install.sh` puts a build into `/opt/x6100-sim`,
and `sim/wsl/make-rootfs.sh` makes a minimal Ubuntu 24.04 around it with
mmdebstrap (the packages are worked out from what the build links
against), as the tarball `wsl --import` takes.
`.github/workflows/simulator-windows.yml` runs both and publishes the zip.

Two small fixes in `src/` that x86 needs and that are harmless on the
radio: `dialog_ft8.c` declared `audio_cb()` with `unsigned int` where it
is defined with `size_t`, and `scheduler.cpp` didn't include `<cstdlib>`.

The radio's LVGL branch only builds its blending code with ARM NEON (its
plain C fallback has a syntax error), so `sim/CMakeLists.txt` builds a
copy of that one file with the fallback fixed; the `lvgl` submodule is
untouched.
