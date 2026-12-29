#!/usr/bin/env bash
#
# X6100 simulator: builds its parts into build-sim (or the folder given):
#
#   arm/libaether_x6100_control.so.0, arm/libx6100sim.so  (sim/arm)
#   x6100-viewer                                          (sim/viewer)
#
# Needs: gcc, gcc-arm-linux-gnueabihf, libsdl2-dev, git. The firmware itself
# isn't built: the simulator runs the released SD card images.

set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "$HERE/.." && pwd)"
OUT="${1:-$REPO/build-sim}"

mkdir -p "$OUT"
"$HERE/arm/build-arm.sh" "$OUT/arm"

echo "== x6100-viewer"
command -v pkg-config >/dev/null && pkg-config --exists sdl2 ||
    { echo "build: needs libsdl2-dev (and pkg-config)" >&2; exit 1; }
# shellcheck disable=SC2046
${CC:-gcc} -O2 -Wall -Wextra -Wno-unused-parameter -fstack-protector-strong -D_FORTIFY_SOURCE=2 \
    -fPIE -pie -Wl,-z,relro,-z,now \
    -o "$OUT/x6100-viewer" "$HERE/viewer/viewer.c" $(pkg-config --cflags --libs sdl2)

echo
echo "Built. Start it with: $HERE/x6100-sim"
