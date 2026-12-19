#!/usr/bin/env bash
#
# X6100 desktop simulator: everything in one go. Builds RHVoice and
# ft8_lib (and liquid-dsp if the system has none) into sim/.deps, then the
# simulator into build-sim. Safe to run again after pulling changes.

set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "$HERE/.." && pwd)"
BUILD="${1:-$REPO/build-sim}"

"$HERE/deps.sh"

git -C "$REPO" submodule update --init lvgl

cmake -S "$REPO" -B "$BUILD" -DX6100_SIM=ON -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DX6100_SIM_DEPS="${X6100_SIM_DEPS:-$HERE/.deps}"
cmake --build "$BUILD" -j"$(nproc 2>/dev/null || echo 2)"

echo
echo "Built. Start it with: $HERE/x6100-sim"
