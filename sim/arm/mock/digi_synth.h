/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  X6100 simulator: the keyboard, beacon, broadcast and picture modes the
 *  simulated BASE plays (PSK31, Olivia, JTTY, WSPR, FST4W, NAVTEX, DSC,
 *  SSTV, WeFax), as symbol streams, frequency tables and charts.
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
#include <stddef.h>
#include <stdint.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

typedef enum {
    DIGI_FSK   = 0, /* sym: the tone, 0 = f0_hz, spaced spacing_hz */
    DIGI_PSK   = 1, /* BPSK31: sym bit 1 = a phase reversal in this bit
                     * (cosine through zero), bit 2 = the carrier's sign
                     * at the start of the bit */
    DIGI_FM    = 2, /* sym: the frequency, f0_hz + sym * spacing_hz, baud
                     * values a second, in between interpolated (SSTV) */
    DIGI_WEFAX = 3, /* a chart: sym = nsym rows of `width` pixels, a bit
                     * each (1 white), packed MSB first; see digi_wefax() */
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
    uint16_t       width;      /* WeFax: pixels a row */
} digi_tx_t;

typedef struct {
    const char *name;
    float       cycle_s;       /* the traffic repeats this often */
    uint16_t    first, count;  /* its transmissions in digi_txs[] */
} digi_channel_t;

/*
 * WeFax at 120 lines a minute, IOC 576, as the stations send it: 5 s of
 * APT START (black and white at 300 Hz), 20 s of phasing (black rows with
 * a white pulse at their end), the chart, 5 s of APT STOP (450 Hz), 9 s
 * of black. White 1925 Hz, black 1075 (the receiver's 1500 Hz centre,
 * 850 Hz shift).
 */
#define DIGI_WEFAX_START_S   5.0
#define DIGI_WEFAX_PHASING_S 20.0
#define DIGI_WEFAX_ROW_S     0.5
#define DIGI_WEFAX_STOP_S    5.0
#define DIGI_WEFAX_BLACK_S   9.0
#define DIGI_WEFAX_BLACK_HZ  1075.0
#define DIGI_WEFAX_WHITE_HZ  1925.0

static inline bool digi_wefax(const digi_tx_t *x, double in, double *f) {
    bool white;
    if (in < DIGI_WEFAX_START_S) {
        white = fmod(in * 300.0, 1.0) < 0.5;
    } else if ((in -= DIGI_WEFAX_START_S) < DIGI_WEFAX_PHASING_S) {
        white = fmod(in, DIGI_WEFAX_ROW_S) >= 0.95 * DIGI_WEFAX_ROW_S;
    } else if ((in -= DIGI_WEFAX_PHASING_S) < x->nsym * DIGI_WEFAX_ROW_S) {
        uint32_t row = (uint32_t)(in / DIGI_WEFAX_ROW_S);
        uint32_t col = (uint32_t)(fmod(in, DIGI_WEFAX_ROW_S) / DIGI_WEFAX_ROW_S * x->width);
        if (col >= x->width) col = x->width - 1u;
        size_t bit = (size_t)row * x->width + col;
        white      = (x->sym[bit >> 3] >> (7 - (bit & 7))) & 1;
    } else if ((in -= x->nsym * DIGI_WEFAX_ROW_S) < DIGI_WEFAX_STOP_S) {
        white = fmod(in * 450.0, 1.0) < 0.5;
    } else if ((in -= DIGI_WEFAX_STOP_S) < DIGI_WEFAX_BLACK_S) {
        white = false;
    } else {
        return false;
    }
    *f = white ? DIGI_WEFAX_WHITE_HZ : DIGI_WEFAX_BLACK_HZ;
    return true;
}

/* How long transmission x lasts. */
static inline double digi_duration(const digi_tx_t *x) {
    if (x->kind == DIGI_WEFAX) {
        return DIGI_WEFAX_START_S + DIGI_WEFAX_PHASING_S + x->nsym * DIGI_WEFAX_ROW_S + DIGI_WEFAX_STOP_S +
               DIGI_WEFAX_BLACK_S;
    }
    return x->nsym / x->baud;
}

/* What transmission x sends `t` seconds into its channel's cycle: the
 * audio frequency above the dial and the amplitude (signed for PSK).
 * False while it is silent. */
static inline bool digi_eval(const digi_tx_t *x, double t, double *f, float *a) {
    double in = t - x->start_s;
    if (in < 0.0) return false;
    if (x->kind == DIGI_WEFAX) {
        *a = 1.0f;
        return digi_wefax(x, in, f);
    }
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
    if (x->kind == DIGI_FM) {
        double frac = pos - k;
        double v    = s + (k + 1 < x->nsym ? (x->sym[k + 1] - (int)s) * frac : 0.0);
        *f          = x->f0_hz + v * x->spacing_hz;
        *a          = 1.0f;
        return true;
    }
    *f = x->f0_hz + s * x->spacing_hz;
    *a = 1.0f;
    return true;
}
