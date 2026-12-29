#!/usr/bin/env bash
#
# X6100 simulator: makes the Windows (WSL2) distribution, a minimal Ubuntu
# 24.04 with the simulator in /opt/x6100-sim, as a tarball for
# "wsl --import". Run on Ubuntu 24.04 (the GitHub runner), after the
# simulator was installed in /opt/x6100-sim with sim/install.sh (with QEMU's
# static ARM translator). The firmware isn't in it: the launcher downloads
# the newest release image the first time it starts.
#
# Needs root (or sudo) and mmdebstrap.
#
# Usage: sudo sim/wsl/make-rootfs.sh OUTPUT.tar.gz

set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
OUT="${1:?usage: make-rootfs.sh OUTPUT.tar.gz}"
OPT=/opt/x6100-sim
SUITE=noble
MIRROR=http://archive.ubuntu.com/ubuntu
SECURITY=http://security.ubuntu.com/ubuntu

for f in bin/x6100-sim bin/x6100-viewer lib/x6100-sim/qemu-arm lib/x6100-sim/arm/libx6100sim.so; do
    [ -e "$OPT/$f" ] || { echo "make-rootfs.sh: install the simulator in $OPT first ($f)" >&2; exit 1; }
done
command -v mmdebstrap >/dev/null || { echo "make-rootfs.sh: needs mmdebstrap" >&2; exit 1; }

# The launcher: bash, unshare/setsid (util-linux), mount, pgrep, ip,
# sqlite3; GitHub downloads (curl, jq, certificates) and unpacking images
# (unzip, debugfs); the private sound server (pulseaudio, pactl); the
# viewer window (SDL2, with its display back ends); time zones (WSL sets
# the Windows one).
pkgs="bash,util-linux,mount,procps,iproute2,sqlite3,tzdata,ca-certificates,curl,jq,unzip,e2fsprogs"
pkgs="$pkgs,pulseaudio,pulseaudio-utils,libsdl2-2.0-0"

mmdebstrap --variant=minbase --components=main,universe \
    --include="$pkgs" \
    --customize-hook="mkdir -p \"\$1/opt\"" \
    --customize-hook="copy-in $OPT /opt" \
    --customize-hook="chown -R root:root \"\$1$OPT\" && chmod -R go-w \"\$1$OPT\"" \
    --customize-hook="upload $HERE/wsl.conf /etc/wsl.conf" \
    --customize-hook="ln -sf $OPT/bin/x6100-sim \"\$1/usr/local/bin/x6100-sim\"" \
    --customize-hook="rm -rf \"\$1/var/lib/apt/lists\"/* \"\$1/var/cache/apt\"/*.bin" \
    "$SUITE" "$OUT" \
    "deb $MIRROR $SUITE main universe" \
    "deb $MIRROR $SUITE-updates main universe" \
    "deb $SECURITY $SUITE-security main universe"

echo "== $OUT: $(du -h "$OUT" | cut -f1)"
