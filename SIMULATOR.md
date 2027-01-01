# X6100 simulator

Runs the radio's firmware on a PC, in a window, with its speech, so you can
show or test the accessibility work without the radio. It runs the
firmware's **own SD card image**, as released (for example `additions-60`):
nothing of the firmware is rebuilt, so the simulator always shows exactly
what a release does, and a new release needs no new simulator.

The image's programs are ARM code; QEMU's user-mode translator runs them on
the PC. Only the radio's hardware is stood in for:

- **The BASE board** (`sim/arm/mock/`): in place of the image's Aether
  control library, the same library's own `control.c` on a simulated
  board. The GUI's settings land in the same registers they would on the
  radio. It sends the IQ sample flow of a patched BASE (R2RFE r13): band
  noise and activity on the HF bands, so the spectrum, waterfall and
  S-meter are the firmware's own DSP working on it. PTT, the ATU (tunes in
  1.5 s and reports the SWR) and SWR scans behave plausibly.
- **Receiver audio**: the simulated BASE also demodulates those signals for
  the mode, filter and RF gain you set, with an AGC, and plays them at the
  VOL setting. The GUI captures it through the radio's own sound device
  names, as from the codec, so its decoders work on it.
- **The screen, buttons and knobs**: a small library preloaded into the
  GUI (`sim/arm/shim.c`) takes the place of its display driver and keeps
  the two planes it draws in shared memory; the viewer window
  (`sim/viewer/`) shows them and turns your keys into the radio's button
  and knob events.
- **Sound**: a private PulseAudio server with the codec's devices under
  their names on the radio; the speaker goes to your PC's sound.
- **Speech** is the firmware's own RHVoice (or eSpeak, in the espeak
  builds), through your PC's sound.

## What's on the air

Digital traffic, each repeating every minute (WSPR, FST4W and WeFax every
two):

- **FT8** on 14.074, 7.074, 3.573, 10.136, 18.100, 21.074, 24.915 and
  28.074: six stations in three QSOs (CQs, reports, RR73s).
- **FT4** on 14.080 and 7.0475: two QSOs from CQ to 73 each minute.
- **FT2** on 14.084 and 7.062: the FT4 QSOs at FT2's speed.
- **JS8** (Normal) on 14.078, 7.078 and 3.578: a heartbeat, a CQ, an SNR
  query and its answer, and a three-frame directed message.
- **PSK31** on 14.070 and 7.040 (on the receiver's 1000 Hz): a CQ, the
  answer and a reply.
- **Olivia** 32/1000 on 14.071 and 7.071 (centred on 1500 Hz): a CQ and
  the answer.
- **JTTY** on 14.090 and 21.090: a CQ on 1500 Hz, the answer on 1800, and
  a reply.
- **WSPR** on 14.0956, 7.0386 and 10.1387: three stations every even
  minute, and two **FST4W-120** stations between them (the WSPR app shows
  both).
- **RTTY** (45.45 baud, 170 Hz) once a minute, from 5 s past: a CQ from
  VE3SIM on 14.0878 (dial 14.087 USB, the RTTY app's default 800 Hz
  centre) and a contest CQ from K1SIM on 7.0438 (dial 7.043).
- **NAVTEX** on 518 and 4209.5 kHz: a weather forecast (ZCZC XE01) once a
  minute.
- **DSC** on 8414.5 and 2187.5 kHz: a test call from a ship (316012345)
  to a coast station (003160001), safety category, once a minute.
- **SSTV** on 14.230, 21.340 and 28.680 (USB): a Robot 36 test card from
  VE3SIM (colour bars, the callsign, a grey scale), from 5 s past each
  minute. The SSTV app doesn't tune: set the frequency yourself (on the
  main screen, the keyboard's F key lets you type it in MHz), then Start
  Auto RX.
- **WeFax** (120 lines a minute, IOC 576) on 7880.0 kHz (DDK3 Hamburg in
  the app's list) and 9110.0 kHz (NMF Boston): a short test chart every
  even minute, with APT START, phasing and APT STOP as the stations send
  them, so Auto RX starts, aligns and saves it by itself. A real chart
  takes 10 minutes or more; this one is 78 rows.

Also: CW stations calling CQ on 14.0255, 14.0312, 7.030, 3.540 and 21.025
(the CW decoder reads them); talkers on 14.205 and 14.250 (USB), 7.150,
7.188 and 3.750 (LSB); a beacon carrier on 14.100; WWV on 5, 10 and 15 MHz
(AM). Tuning off a station changes its pitch; the wrong sideband is silent.

Where the traffic comes from:

- FT8, FT4, FT2 and RTTY: the scripts in `sim/arm/mock/base_mock.c`.
- JS8: `sim/tools/js8_traffic_gen.cpp`; the firmware's own JS8 engine
  encodes it into `sim/arm/mock/js8_traffic.h`
  (`sim/tools/make-js8-traffic.sh`).
- PSK31, Olivia, JTTY, WSPR, FST4W, NAVTEX, DSC, SSTV and WeFax:
  `sim/tools/digi_traffic_gen.c`. The firmware's own encoders make it
  (the SSTV picture's tones are taken from its SSTV encoder as it makes
  them; NAVTEX and DSC, which it only receives, are made the way its test
  generators do; WeFax as the stations send it); then the generator plays
  each transmission the way the simulator does, with noise, into the
  firmware's own decoders, and writes `sim/arm/mock/digi_traffic.h` only
  if every one decodes (`sim/tools/make-digi-traffic.sh`; it needs
  libliquid-dev, libpng-dev and libsndfile1-dev).
- `sim/tools/check-mock-traffic.sh` then runs the simulated BASE itself,
  tuned as the apps tune it, and plays what its receiver hears into those
  decoders.

Run the two scripts again after changing the traffic, or when the
firmware's encoders change.

Not simulated: SITOR-B stations other than NAVTEX, Wi-Fi, Bluetooth, GPS, USB CAT and BASE firmware upgrades.
Programs the firmware starts itself (shell commands, Winlink's modems)
don't run, so Winlink can't connect. Network CAT works with `--network`.

Works on Linux and on Windows 10 or 11 through WSL2.

## Windows

Download `Get-X6100-Simulator.cmd` from the repository's
"simulator-latest" release and run it. It installs WSL2 if needed (one
restart), the simulator, and a Start menu and desktop shortcut, then
starts it. Run it again to update; your settings are kept. Details:
`sim/wsl/README-Windows.txt`.

## Linux

Needs: `qemu-user-static` (its static `qemu-arm-static`), PulseAudio or
PipeWire's pulse server, `pulseaudio` (the daemon, for the private
server) and `pactl`, `e2fsprogs` (debugfs), `unzip`, `curl`, `jq`,
`sqlite3`, `util-linux`, SDL2. To build: `gcc`, `gcc-arm-linux-gnueabihf`,
`libsdl2-dev`, `git`.

Ubuntu or Debian:

```sh
sudo apt install qemu-user-static pulseaudio pulseaudio-utils e2fsprogs unzip curl jq \
    sqlite3 libsdl2-dev gcc-arm-linux-gnueabihf git
sim/build.sh            # into build-sim/
sim/x6100-sim           # downloads the newest additions-NN image and starts it
```

Arch: `qemu-user-static`, `pulseaudio` (or `pipewire-pulse` plus
`pulseaudio` for the daemon), `e2fsprogs`, `unzip`, `curl`, `jq`,
`sqlite`, `sdl2`, and an `arm-linux-gnueabihf` toolchain from the AUR to
build.

To install somewhere: `sim/install.sh DEST build-sim /usr/bin/qemu-arm-static`.

## Running

```
x6100-sim [--firmware latest|TAG|FILE] [--offline] [--scale N] [--network] [--reset]
```

- `--firmware latest` (the default): the newest `additions-NN` release of
  the repository; without a connection, the firmware used last. `TAG`:
  that release, for example `espeak-59`. `FILE`: an image of your own,
  `sdcard.img` or `sdcard.img.zip`.
- `--offline`: don't look on GitHub; the firmware used last.
- `--scale 2`: a window twice the radio's 800 x 480 (for videos).
- `--reset`: start again from the image's default settings.
- `--network`: share the PC's network: the GUI then listens on UDP ports
  50001 to 50003 for network CAT (wfview and the like) and sends FT8
  decodes over UDP, as the radio does.

Each image is unpacked once (about 400 MB) into
`~/.local/share/x6100-sim/firmware/`; the newest three are kept. Settings,
logs and recordings are in `~/.local/share/x6100-sim/sd`, the radio's SD
card data partition. Speech is on from the start (Settings > Voice:
Always). The console shows the simulator's messages and the GUI's log;
the simulator's window itself isn't readable by a screen reader.

Close the window, press Ctrl+C in the console, or hold Alt+P (power off):
the GUI saves its settings and stops.

## Keys

Hold Alt with these for the radio's controls:

| Keys | Radio |
| --- | --- |
| Up, Down (Shift: ten steps), mouse wheel | main tuning knob |
| Left, Right; Home | VOL knob; press VOL |
| Page Up, Page Down; End | MFK knob; press MFK |
| G, A, K, M, D, L | GEN, APP, KEY, MSG, DFN, DFL |
| 1 to 5 | F1 to F5 (the buttons under the screen; F1 is the page button) |
| Z, P | LOCK, POWER |
| T, comma, period | PTT, band down, band up |
| Q, C, S, B, R, U, V, N, F | AM/FM, CW, SSB, A/B, PRE, ATU, V/M, AGC, FST |
| H | this list, in the console |

Holding a key holds the button, so long presses work (KEY's long press is
Speak status by default from the firmware after additions-60). Keys
without Alt are a USB keyboard plugged into the radio, with the
firmware's screen reader keys: hold Caps Lock or Insert with S (status),
M (meters), K (keys) or F1 (help).

## Making a video

Record the window and your PC's sound with OBS Studio (on Windows, run OBS
on the Windows side and capture the simulator's window), or on Linux with
ffmpeg:

```sh
ffmpeg -f x11grab -framerate 30 -video_size 1600x960 -i :0.0+X,Y \
    -f pulse -i default.monitor -c:v libx264 -preset veryfast -crf 20 \
    -c:a aac demo.mp4
```

(`--scale 2` gives the 1600 x 960 window; X,Y is where it is on screen.)

## Sandbox

The launcher runs everything in a small sandbox (user, mount and PID
namespaces; no root needed), because the firmware does things on the
radio that it shouldn't on a PC:

- `/` is the image's own files (a copy of the unpacked image), never the
  PC's. `/dev`, `/tmp` and `/run` are private and empty, as at the radio's
  boot: no access to the PC's devices, its D-Bus (so the Wi-Fi and
  Bluetooth code can't reach NetworkManager or BlueZ) or its sound mixer.
- `/mnt` is the simulator's own folder, `~/.local/share/x6100-sim/sd`.
- The GUI's sound goes to the simulator's private sound server; only its
  speaker output reaches the PC's.
- There is no network unless you pass `--network`.
- Powering off closes the simulator.

On Ubuntu 23.10 and later (but not WSL), AppArmor stops ordinary programs
from making user namespaces; if the launcher says it couldn't make the
sandbox, allow it for this session with
`sudo sysctl kernel.apparmor_restrict_unprivileged_userns=0`.

## How it works

`sim/x6100-sim` finds the image (downloading release assets from GitHub,
checked against their SHA-256), reads its root partition with `debugfs`
(no loop mount, no root), and puts in the simulator's two ARM libraries
(`sim/arm/build-arm.sh`): `libaether_x6100_control.so.0` in place of the
image's, and `libx6100sim.so`, preloaded into the GUI. Then, in the
sandbox, it starts the private sound server, the viewer, and the image's
`/usr/sbin/x6100_gui` under QEMU, as the radio's `x6100_daemon` would.

`libx6100sim.so` provides, in place of the image's: the display functions
of `lv_drivers/display/drm.h` (the same two planes, primary and overlay,
and the same rotation as the radio), the ALSA mixer calls (the codec's
controls, which a PC doesn't have), and `readdir()` for 32-bit programs:
under QEMU, ext4 gives them 64-bit directory positions the old 32-bit
`readdir()` can't return, and RHVoice (built without large file support)
then finds no voices.

The ARM libraries are built against the image's glibc (2.36) and nothing
else from the image; `build-arm.sh` refuses a library that needs a newer
glibc. The display shim uses the LVGL headers of this repository's
`lvgl` submodule and `lv_conf.h`, which must match the firmware's. If a
firmware release uses a newer control library than the simulator knows,
the launcher says so: the simulator then needs that library's new
functions.

The Windows package: `sim/install.sh` puts a build into `/opt/x6100-sim`
with QEMU's static ARM translator, and `sim/wsl/make-rootfs.sh` makes a
minimal Ubuntu 24.04 around it with mmdebstrap, as the tarball
`wsl --import` takes. `.github/workflows/simulator-windows.yml` runs both
and publishes the "simulator-latest" release.
