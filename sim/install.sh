#!/usr/bin/env bash
#
# X6100 simulator: installs a build (sim/build.sh) into DEST:
#
#   DEST/bin/x6100-sim, DEST/bin/x6100-viewer
#   DEST/lib/x6100-sim/arm/      the libraries that go into the image
#   DEST/lib/x6100-sim/qemu-arm  QEMU's ARM translator (static), if given
#
#   sim/install.sh DEST [BUILD] [QEMU_ARM_STATIC]

set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "$HERE/.." && pwd)"
DEST="${1:?usage: install.sh DEST [BUILD] [QEMU_ARM_STATIC]}"
BUILD="${2:-$REPO/build-sim}"
QEMU="${3:-}"

install -d -m 755 "$DEST/bin" "$DEST/lib/x6100-sim/arm"
install -m 755 "$HERE/x6100-sim" "$DEST/bin/x6100-sim"
install -m 755 "$BUILD/x6100-viewer" "$DEST/bin/x6100-viewer"
install -m 755 "$BUILD/arm/libaether_x6100_control.so.0" "$BUILD/arm/libx6100sim.so" "$DEST/lib/x6100-sim/arm/"
if [ -n "$QEMU" ]; then
    # Static: it runs inside the image, without this system's libraries.
    if file -L "$QEMU" 2>/dev/null | grep -q 'dynamically linked'; then
        echo "install: $QEMU isn't static (qemu-user-static's qemu-arm-static is)" >&2
        exit 1
    fi
    install -m 755 "$QEMU" "$DEST/lib/x6100-sim/qemu-arm"
fi
echo "Installed in $DEST"
