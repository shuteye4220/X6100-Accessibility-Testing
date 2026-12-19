#!/usr/bin/env bash
#
# X6100 desktop simulator: builds the two libraries the radio's firmware
# uses that distributions don't package the same way (RHVoice with its
# core headers, and the ft8_lib fork), at the versions the radio ships,
# into sim/.deps. Nothing is installed system-wide.
#
# System packages come first; see SIMULATOR.md.

set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PREFIX="${X6100_SIM_DEPS:-$HERE/.deps}"
WORK="$PREFIX/src"

# Same versions as AetherX6100Buildroot's package recipes.
LIQUID_TAG="v1.6.0"
RHVOICE_TAG="1.14.0"
FT8LIB_REPO="https://github.com/gdyuldin/ft8_lib"
FT8LIB_COMMIT="73b0db861dc41c7ca9f3dedc73ee148daa06dd0e"

JOBS="$(nproc 2>/dev/null || echo 2)"

need() {
    command -v "$1" >/dev/null 2>&1 || { echo "deps.sh: '$1' is needed; see SIMULATOR.md" >&2; exit 1; }
}
need git
need scons
need make
need cc
need c++

mkdir -p "$WORK" "$PREFIX/lib" "$PREFIX/include"

# --- liquid-dsp (DSP), only if the system has none --------------------
#
# Ubuntu/Debian: libliquid-dev. Arch has it only in the AUR (liquid-dsp),
# so without it this builds it here.

if echo '#include <liquid/liquid.h>' | cc -E -x c - >/dev/null 2>&1; then
    echo "== liquid-dsp: using the system's"
elif [ -f "$PREFIX/lib/libliquid.so" ]; then
    echo "== liquid-dsp: already built"
else
    echo "== liquid-dsp $LIQUID_TAG"
    need autoconf
    if [ ! -d "$WORK/liquid-dsp" ]; then
        git clone --depth 1 -b "$LIQUID_TAG" https://github.com/jgaeddert/liquid-dsp.git "$WORK/liquid-dsp"
    fi
    (
        cd "$WORK/liquid-dsp"
        ./bootstrap.sh
        ./configure --prefix="$PREFIX"
        make -j"$JOBS"
        make install
    )
fi

# --- RHVoice (speech) ------------------------------------------------

if [ ! -f "$PREFIX/lib/libRHVoice_core.so" ]; then
    echo "== RHVoice $RHVOICE_TAG"
    if [ ! -d "$WORK/rhvoice" ]; then
        git clone --depth 1 -b "$RHVOICE_TAG" --recurse-submodules --shallow-submodules \
            https://github.com/RHVoice/RHVoice.git "$WORK/rhvoice"
    fi
    (
        cd "$WORK/rhvoice"
        # Like the radio: PulseAudio output, English with the SLT voice.
        scons -j"$JOBS" prefix="$PREFIX" sysconfdir="$PREFIX/etc" \
            audio_libs=pulse languages=english
        scons prefix="$PREFIX" sysconfdir="$PREFIX/etc" \
            audio_libs=pulse languages=english install
        # The GUI uses RHVoice's core C++ API, whose headers RHVoice
        # doesn't install; the radio's buildroot copies them the same way.
        mkdir -p "$PREFIX/include/RHVoice/core"
        cp -a src/include/*.h src/include/*.hpp "$PREFIX/include/RHVoice/"
        cp -a src/include/core/*.h* "$PREFIX/include/RHVoice/core/"
    )
else
    echo "== RHVoice: already built"
fi

# --- ft8_lib (FT8/FT4) -----------------------------------------------

if [ ! -f "$PREFIX/lib/libft8.so" ]; then
    echo "== ft8_lib ${FT8LIB_COMMIT:0:12}"
    if [ ! -d "$WORK/ft8_lib/.git" ]; then
        git init -q "$WORK/ft8_lib"
        git -C "$WORK/ft8_lib" remote add origin "$FT8LIB_REPO"
    fi
    git -C "$WORK/ft8_lib" fetch -q --depth 1 origin "$FT8LIB_COMMIT"
    git -C "$WORK/ft8_lib" checkout -q FETCH_HEAD
    (
        cd "$WORK/ft8_lib"
        rm -rf .build
        # Its Makefile builds with AddressSanitizer; a shared library
        # built that way can't load into the GUI, so plain flags here.
        make lib CFLAGS="-O2 -fPIC" CPPFLAGS="-std=c11 -I." LDFLAGS="-lm"
        mkdir -p "$PREFIX/include/ft8lib"
        cp ft8/*.h "$PREFIX/include/ft8lib/"
        cp .build/libft8.so "$PREFIX/lib/"
    )
else
    echo "== ft8_lib: already built"
fi

echo "== done: $PREFIX"
