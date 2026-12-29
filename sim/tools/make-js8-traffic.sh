#!/usr/bin/env bash
#
# X6100 simulator: remakes sim/arm/mock/js8_traffic.h (see
# js8_traffic_gen.cpp) with the JS8 engine of the firmware branch.
# Needs g++ (C++20), libboost-dev, libfftw3-dev.
#
#   sim/tools/make-js8-traffic.sh [FIRMWARE_REF]   (default origin/accessibility-additions)

set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "$HERE/../.." && pwd)"
REF="${1:-origin/accessibility-additions}"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

git -C "$REPO" archive "$REF" third-party/js8core | tar -x -C "$WORK"
J="$WORK/third-party/js8core"
OBJS=()
for f in protocol/varicode protocol/jsc protocol/jsc_map protocol/jsc_list protocol/costas \
         protocol/constants protocol/submode protocol/time_utils decoder/legacy_decoder; do
    g++ -std=c++20 -O1 -w -I"$J/include" -I"$J" -c "$J/src/$f.cpp" -o "$WORK/$(basename "$f").o"
    OBJS+=("$WORK/$(basename "$f").o")
done
g++ -std=c++20 -O1 -I"$J/include" -I"$J" -o "$WORK/gen" "$HERE/js8_traffic_gen.cpp" "${OBJS[@]}" -lfftw3f
"$WORK/gen" >"$WORK/js8_traffic.h"
mv "$WORK/js8_traffic.h" "$REPO/sim/arm/mock/js8_traffic.h"
echo "Made sim/arm/mock/js8_traffic.h from $REF"
