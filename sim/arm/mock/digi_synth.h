/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  X6100 simulator: the keyboard and broadcast digital modes the simulated
 *  BASE plays (PSK31, Olivia, JTTY, WSPR, NAVTEX, DSC), as symbol streams.
 *
 *  digi_traffic.h (made by sim/tools/digi_traffic_gen.c with the
 *  firmware's own encoders) holds the transmissions; this is how one
 *  sounds at a given moment. Shared by the simulated BASE and by the
 *  generator, which checks with the firmware's decoders that what is
 *  played here decodes.
 */

#pragma once

#include <math.h>
#include <stdbool.h>
#include <stdint.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

typedef enum {
    DIGI_FSK = 0, /* sym: the tone, 0 = f0_hz, spaced spacing_hz */
    DIGI_PSK = 1, /* BPSK31: sym bit 1 = a phase reversal in this bit
                   * (cosine through zero), bit 2 = the carrier's sign
                   * at the start of the bit */
} digi_kind_t;

typedef struct {
    uint8_t        kind;
    uint8_t        level_db;   /* above the noise; the channel's level is 20 */
    float          start_s;    /* into the channel's cycle */
    float          baud;
    float          spacing_hz; /* FSK */
    float          f0_hz;      /* audio, with the dial on the channel */
    uint32_t       nsym;
    const uint8_t *sym;
    const char    *text;       /* what it sends, for reading the header */
} digi_tx_t;

typedef struct {
    const char *name;
    float       cycle_s;       /* the traffic repeats this often */
    uint16_t    first, count;  /* its transmissions in digi_txs[] */
} digi_channel_t;

/* What transmission x sends `t` seconds into its channel's cycle: the
 * audio frequency above the dial and the amplitude (signed for PSK).
 * False while it is silent. */
static inline bool digi_eval(const digi_tx_t *x, double t, double *f, float *a) {
    double in = t - x->start_s;
    if (in < 0.0) return false;
    double   pos = in * x->baud;
    uint32_t k   = (uint32_t)pos;
    if (k >= x->nsym) return false;
    uint8_t s = x->sym[k];
    if (x->kind == DIGI_PSK) {
        float sign = (s & 2) ? -1.0f : 1.0f;
        *f         = x->f0_hz;
        *a         = (s & 1) ? sign * (float)cos(M_PI * (pos - k)) : sign;
        return true;
    }
    *f = x->f0_hz + s * x->spacing_hz;
    *a = 1.0f;
    return true;
}
