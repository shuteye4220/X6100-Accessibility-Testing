#!/usr/bin/env bash
#
# X6100 desktop simulator: copies a build into an install folder, for
# packaging (the Windows/WSL image) or to run it from outside the repo:
#
#   DEST/bin/x6100-sim       the launcher
#   DEST/bin/x6100_gui       the simulator build of the GUI
#   DEST/share/              images, default settings, cty.dat
#   DEST/deps/               RHVoice, ft8_lib (and liquid-dsp)
#
# The deps folder must be where the build expects it: build with
# X6100_SIM_DEPS=DEST/deps (RHVoice finds its voices by the path it was
# built with, and the GUI finds the libraries by its RPATH).
#
# Usage: sim/install.sh BUILD_DIR DEST

set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "$HERE/.." && pwd)"
BUILD="$(cd "${1:?usage: install.sh BUILD_DIR DEST}" && pwd)"
DEST="${2:?usage: install.sh BUILD_DIR DEST}"

rpath="$(readelf -d "$BUILD/src/x6100_gui" | sed -n 's/.*R\(UN\)\{0,1\}PATH.*\[\(.*\)\]/\2/p')"
case ":$rpath:" in
    *":$DEST/deps/lib:"*) ;;
    *) false ;;
esac || {
    echo "install.sh: this build looks for its libraries in '$rpath'," >&2
    echo "not $DEST/deps/lib; build it with X6100_SIM_DEPS=$DEST/deps" >&2
    exit 1
}

mkdir -p "$DEST/bin" "$DEST/share"
install -m 755 "$BUILD/src/x6100_gui" "$DEST/bin/x6100_gui"
install -m 755 "$HERE/x6100-sim" "$DEST/bin/x6100-sim"
rm -rf "$DEST/share/images"
cp -R "$REPO/images" "$DEST/share/images"
install -m 644 "$BUILD/params.db" "$DEST/share/params.db"
install -m 644 "$REPO/third-party/cty/cty.dat" "$DEST/share/cty.dat"

# Only what runs: not the sources and headers deps.sh built from.
rm -rf "$DEST/deps/src" "$DEST/deps/include"

echo "Installed in $DEST; run $DEST/bin/x6100-sim"
