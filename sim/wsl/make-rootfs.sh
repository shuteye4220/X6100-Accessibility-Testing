#!/usr/bin/env bash
#
# X6100 desktop simulator: makes the Windows (WSL2) distribution, a
# minimal Ubuntu 24.04 with the simulator in /opt/x6100-sim, as a tarball
# for "wsl --import". Run on Ubuntu 24.04 (the GitHub runner), after the
# simulator was built with X6100_SIM_DEPS=/opt/x6100-sim/deps and installed
# there with sim/install.sh: the runtime packages are worked out from what
# that build links against.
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

[ -x "$OPT/bin/x6100_gui" ] || { echo "make-rootfs.sh: install the simulator in $OPT first" >&2; exit 1; }
command -v mmdebstrap >/dev/null || { echo "make-rootfs.sh: needs mmdebstrap" >&2; exit 1; }

# The packages that provide the system libraries the simulator and its
# deps load (those in $OPT/deps are carried along).
pkgs="$(
    { ldd "$OPT/bin/x6100_gui"; find "$OPT/deps/lib" -name '*.so*' -type f -exec ldd {} \; ; } 2>/dev/null \
    | awk '/=> \// { print $3 }' | grep -v "^$OPT/" | sort -u \
    | while read -r lib; do dpkg -S "$(readlink -f "$lib")" 2>/dev/null || dpkg -S "$lib" 2>/dev/null || true; done \
    | cut -d: -f1 | sed 's/,.*//' | sort -u | tr '\n' ',' | sed 's/,$//'
)"

# Plus: the launcher (bash, unshare, mount, pgrep, ip, sqlite3), the
# keyboard maps the GUI's USB keyboard support reads, time zones (WSL sets
# the Windows one), and SDL's display back ends.
extra="bash,util-linux,mount,procps,iproute2,sqlite3,xkb-data,tzdata,libsdl2-2.0-0,ca-certificates"

echo "== runtime packages: $pkgs,$extra"

mmdebstrap --variant=minbase --components=main,universe \
    --include="$pkgs,$extra" \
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
