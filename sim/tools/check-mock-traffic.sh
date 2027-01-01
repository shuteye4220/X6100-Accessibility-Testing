#!/usr/bin/env bash
#
# X6100 simulator: plays the simulated BASE's PSK31, Olivia, JTTY, WSPR,
# FST4W, SSTV, WeFax, NAVTEX and DSC traffic, as the receiver hears it, into the firmware's own
# decoders (mock_check.c), and checks they read it. Needs gcc,
# libliquid-dev, libsndfile1-dev and the
# sources sim/arm/build-arm.sh fetches (run that once first).
#
#   sim/tools/check-mock-traffic.sh [FIRMWARE_REF]   (default origin/accessibility-additions)

set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "$HERE/../.." && pwd)"
REF="${1:-origin/accessibility-additions}"
DEPS="${X6100_SIM_DEPS:-$REPO/sim/.deps}"
CTL="$DEPS/src/X6100Control"
FT8="$DEPS/src/ft8_lib"
[ -d "$CTL/src" ] && [ -d "$FT8/ft8" ] || { echo "check-mock-traffic: run sim/arm/build-arm.sh first" >&2; exit 1; }

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
git -C "$REPO" archive "$REF" src | tar -x -C "$WORK"
S="$WORK/src"

{
    echo "static const char *const psk_varicode[128] = {"
    awk '/static const char \*const varicode\[128\] = \{/ { on = 1; next } on && /^};/ { exit } on' "$S/psk_tx.c"
    echo "};"
} >"$WORK/psk_varicode.inc"
mkdir -p "$WORK/stub" "$WORK/inc"
cat >"$WORK/stub/dsp.h" <<'H'
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define AUDIO_SUB_INVALID (0)
typedef void (*audio_float_cb_t)(size_t n, float *samples);
uint32_t dsp_audio_subscribe_float(audio_float_cb_t cb, uint32_t target_rate_hz);
void dsp_audio_set_active(uint32_t id, bool active);
H
: >"$WORK/stub/audio.h"
cp "$S/psk_rx.c" "$S/psk_rx.h" "$S/psk_tx.h" "$WORK/stub/"
ln -s "$FT8/ft8" "$WORK/inc/ft8lib"

M="$REPO/sim/arm/mock"
gcc -std=gnu11 -O2 -w -I"$WORK/stub" -I"$WORK" -I"$S" -I"$S/jtty" -I"$REPO/sim/arm/include" \
    -I"$CTL/include" -I"$CTL/src" -I"$WORK/inc" -I"$FT8" -I"$M" \
    -o "$WORK/mock_check" "$HERE/mock_check.c" "$M/control_wrap.c" "$M/base_mock.c" \
    "$FT8"/ft8/{constants,crc,encode,message,text,hashtable}.c \
    "$WORK/stub/psk_rx.c" "$S"/{olivia.c,olivia_rx.c,olivia_demod.c,olivia_resamp.c} \
    "$S"/jtty/{jtty_rx.c,jtty_demod.c,jtty_fec.c,jtty_source.c,jtty_proto.c} \
    "$S"/navtex/{sitorb.c,decoder.c} "$S"/dsc/dsc_decoder.c \
    "$S"/{wspr_demod.c,wspr_fano.c,wspr_encode.c} "$S"/wsprd/{wsprd_utils.c,nhash.c} \
    "$S"/{fst4w_decode.c,fst4w_ldpc.c} "$S"/sstv/{decoder.c,vis.c} "$S"/wefax/decoder.c \
    -lliquid -lsndfile -lm -lpthread

norm() { tr -cd 'A-Za-z0-9\n' | tr a-z A-Z; }
bad=0
check() { # mode expected...
    local mode="$1" out
    shift
    out="$("$WORK/mock_check" "$mode" 2>/dev/null | norm)"
    for want in "$@"; do
        if grep -q "$(printf '%s' "$want" | norm)" <<<"$out"; then
            echo "$mode: decoded \"$want\""
        else
            echo "$mode: NOT DECODED \"$want\""
            bad=1
        fi
    done
}
check psk "CQ CQ CQ de VE3SIM VE3SIM pse k" "VE3SIM de K1SIM K1SIM kn" "K1SIM de VE3SIM ur rst 599 599 name Sim qth Ottawa btu kn"
check olivia "CQ CQ DE VE3SIM VE3SIM K" "VE3SIM DE G4SIM UR 599 BK"
check jtty "CQ VE3SIM FN25" "VE3SIM K1SIM FN42" "K1SIM VE3SIM GOOD SIGNAL HERE 73"
check wspr "VE3SIM FN25 37" "K1SIM FN42 30" "G4SIM IO91 23" "FST4W VA3SIM FN25 30" "FST4W W2SIM FN20 27"
check navtex "ZCZC XE01" "WEATHER FORECAST: WIND SW 4, SEA SLIGHT, VISIBILITY GOOD." "NNNN"
check sstv "SSTV Robot 36 PICTURE"
check wefax "WEFAX CHART STOP"
check dsc "120 0 31 60 0 10 108 31 60 12 34 50 118 126 126 126 126 126 126 126 117"
exit $bad
