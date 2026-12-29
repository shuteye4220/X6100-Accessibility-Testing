#!/usr/bin/env bash
#
# X6100 simulator: the two ARM libraries that go into an SD card image.
#
#   libaether_x6100_control.so.0  in place of the image's: the Aether X6100
#                                 Control library's own control.c on a
#                                 simulated BASE board (mock/)
#   libx6100sim.so                preloaded into the GUI: display, mixer,
#                                 readdir (shim.c, readdir32.c)
#
# Needs an armhf cross compiler (gcc-arm-linux-gnueabihf) and git. Nothing
# from the image is needed to build: the image's own libraries (LVGL,
# PulseAudio) are found when the GUI runs.
#
#   sim/arm/build-arm.sh OUT_DIR

set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "$HERE/../.." && pwd)"
OUT="${1:?usage: build-arm.sh OUT_DIR}"
DEPS="${X6100_SIM_DEPS:-$HERE/../.deps}"
CC="${CROSS_CC:-arm-linux-gnueabihf-gcc}"

# The control library the radio's buildroot builds (its CMake calls it 0.15.3).
X6100CONTROL_REPO="https://github.com/OpenX6100/X6100Control.git"
X6100CONTROL_TAG="v0.16.3"
# The ft8_lib fork the firmware uses: the simulated stations' messages.
FT8LIB_REPO="https://github.com/gdyuldin/ft8_lib"
FT8LIB_COMMIT="73b0db861dc41c7ca9f3dedc73ee148daa06dd0e"

# The newest glibc symbol version the libraries may use: the image's glibc.
GLIBC_MAX="2.36"

fetch() { # dir repo ref
    if [ ! -d "$1/.git" ]; then
        rm -rf "$1"
        git init -q "$1"
        git -C "$1" remote add origin "$2"
    fi
    if ! git -C "$1" rev-parse -q --verify "$3^{commit}" >/dev/null 2>&1; then
        git -C "$1" fetch -q --depth 1 origin "$3"
        git -C "$1" checkout -q FETCH_HEAD
    else
        git -C "$1" checkout -q "$3"
    fi
}

command -v "$CC" >/dev/null || { echo "build-arm: needs $CC (gcc-arm-linux-gnueabihf)" >&2; exit 1; }

mkdir -p "$DEPS/src" "$OUT"
fetch "$DEPS/src/X6100Control" "$X6100CONTROL_REPO" "refs/tags/$X6100CONTROL_TAG"
fetch "$DEPS/src/ft8_lib" "$FT8LIB_REPO" "$FT8LIB_COMMIT"
git -C "$REPO" submodule update --init lvgl

CTL="$DEPS/src/X6100Control"
FT8="$DEPS/src/ft8_lib"
OBJ="$(mktemp -d)"
trap 'rm -rf "$OBJ"' EXIT

# The radio's CPU (Cortex-A7). No -D_GNU_SOURCE in the flags: glibc 2.38+
# headers would then use C23 strtol() names (GLIBC_2.38) the image lacks.
CFLAGS=(-include "$HERE/glibc_compat.h" -O2 -fPIC -mcpu=cortex-a7 -mfpu=neon-vfpv4 -mfloat-abi=hard
        -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers
        -fstack-protector-strong -D_FORTIFY_SOURCE=2)
LDFLAGS=(-shared -Wl,-z,relro,-z,now -Wl,--as-needed)

echo "== libaether_x6100_control.so.0 (simulated BASE)"
# ft8_lib: built in, hidden, so the image's own libft8 is untouched.
FT8_OBJS=()
for f in constants crc encode message text hashtable; do
    "$CC" "${CFLAGS[@]}" -fvisibility=hidden -std=gnu11 -I"$FT8" -w \
        -c "$FT8/ft8/$f.c" -o "$OBJ/ft8_$f.o"
    FT8_OBJS+=("$OBJ/ft8_$f.o")
done
mkdir -p "$OBJ/inc"
ln -sfn "$FT8/ft8" "$OBJ/inc/ft8lib"
CTL_INC=(-I"$HERE/include" -I"$CTL/include" -I"$CTL/src" -I"$OBJ/inc" -I"$HERE/mock")
for f in control_wrap base_mock base_audio; do
    "$CC" "${CFLAGS[@]}" -std=gnu11 "${CTL_INC[@]}" -c "$HERE/mock/$f.c" -o "$OBJ/$f.o"
done
"$CC" "${LDFLAGS[@]}" -Wl,-soname,libaether_x6100_control.so.0 \
    -o "$OUT/libaether_x6100_control.so.0" \
    "$OBJ/control_wrap.o" "$OBJ/base_mock.o" "$OBJ/base_audio.o" "${FT8_OBJS[@]}" -lm -lpthread -ldl

echo "== libx6100sim.so (display, mixer, readdir)"
LV_INC=(-DLV_CONF_INCLUDE_SIMPLE -DLV_LVGL_H_INCLUDE_SIMPLE -I"$REPO" -I"$REPO/lvgl" -I"$HERE")
"$CC" "${CFLAGS[@]}" -std=gnu11 "${LV_INC[@]}" -c "$HERE/shim.c" -o "$OBJ/shim.o"
"$CC" "${CFLAGS[@]}" -std=gnu11 -c "$HERE/readdir32.c" -o "$OBJ/readdir32.o"
# LVGL's functions are left for the GUI's own liblvgl to provide.
"$CC" "${LDFLAGS[@]}" -Wl,-soname,libx6100sim.so -o "$OUT/libx6100sim.so" \
    "$OBJ/shim.o" "$OBJ/readdir32.o" -lpthread -ldl

# Nothing newer than the image's glibc.
for lib in "$OUT/libaether_x6100_control.so.0" "$OUT/libx6100sim.so"; do
    too_new="$(arm-linux-gnueabihf-readelf -W --dyn-syms "$lib" 2>/dev/null |
        grep -oE '@GLIBC_[0-9.]+' | sort -u | sed 's/@GLIBC_//' |
        awk -v max="$GLIBC_MAX" '{ split($0, a, "."); split(max, b, ".");
            if (a[1] > b[1] || (a[1] == b[1] && a[2] > b[2])) print }')"
    if [ -n "$too_new" ]; then
        echo "build-arm: $lib needs glibc $too_new, newer than the image's $GLIBC_MAX" >&2
        exit 1
    fi
done
echo "Built in $OUT"
