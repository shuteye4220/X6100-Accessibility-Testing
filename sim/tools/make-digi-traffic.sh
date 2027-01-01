#!/usr/bin/env bash
#
# X6100 simulator: remakes sim/arm/mock/digi_traffic.h (see
# digi_traffic_gen.c) with the encoders and decoders of the firmware
# branch. Needs gcc, libliquid-dev, libpng-dev and libsndfile1-dev.
#
#   sim/tools/make-digi-traffic.sh [FIRMWARE_REF]   (default origin/accessibility-additions)

set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "$HERE/../.." && pwd)"
REF="${1:-origin/accessibility-additions}"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

git -C "$REPO" archive "$REF" src | tar -x -C "$WORK"
S="$WORK/src"

# psk_tx.c's varicode table (the rest of psk_tx.c needs the whole GUI).
{
    echo "static const char *const psk_varicode[128] = {"
    awk '/static const char \*const varicode\[128\] = \{/ { on = 1; next } on && /^};/ { exit } on' "$S/psk_tx.c"
    echo "};"
} >"$WORK/psk_varicode.inc"
grep -c '"' "$WORK/psk_varicode.inc" | grep -q '^128$' || { echo "make-digi-traffic: no varicode table in psk_tx.c" >&2; exit 1; }

# Stand-ins for the GUI's DSP headers, for psk_rx.c (the generator
# provides the two functions).
mkdir -p "$WORK/stub"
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
# psk_rx.c from beside the stand-ins: its "audio.h" and "dsp.h" are then theirs.
cp "$S/psk_rx.c" "$S/psk_rx.h" "$S/psk_tx.h" "$WORK/stub/"

# The SSTV encoder with its sin() as the generator's sstv_sin_capture():
# the generator takes each sample's frequency from it.
printf '#include <math.h>\ndouble sstv_sin_capture(double);\n#define sin sstv_sin_capture\n' >"$WORK/sstv_hook.h"
gcc -std=gnu11 -O2 -w -include "$WORK/sstv_hook.h" -I"$S" -I"$S/sstv" -c "$S/sstv/encoder.c" -o "$WORK/sstv_encoder.o"

SRCS=(sstv/decoder.c sstv/vis.c wefax/decoder.c fst4w_decode.c fst4w_ldpc.c wspr_demod.c wspr_fano.c
      wsprd/wsprd_utils.c wsprd/nhash.c olivia.c olivia_rx.c olivia_demod.c olivia_resamp.c wspr_encode.c
      jtty/jtty_pack.c jtty/jtty_proto.c jtty/jtty_source.c jtty/jtty_rx.c jtty/jtty_demod.c jtty/jtty_fec.c
      navtex/sitorb.c navtex/decoder.c dsc/dsc_decoder.c)
gcc -std=gnu11 -O2 -w -I"$WORK/stub" -I"$WORK" -I"$S" -I"$S/jtty" -I"$REPO/sim/arm/mock" \
    -o "$WORK/gen" "$HERE/digi_traffic_gen.c" "$WORK/stub/psk_rx.c" "$WORK/sstv_encoder.o" \
    "${SRCS[@]/#/$S/}" -lliquid -lpng -lsndfile -lm -lpthread
"$WORK/gen" "$WORK/digi_traffic.h"
mv "$WORK/digi_traffic.h" "$REPO/sim/arm/mock/digi_traffic.h"
echo "Made sim/arm/mock/digi_traffic.h from $REF"
