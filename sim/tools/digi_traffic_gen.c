/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 *
 *  X6100 simulator: makes sim/arm/mock/digi_traffic.h, the keyboard and
 *  broadcast digital mode traffic the simulated BASE plays: PSK31, Olivia,
 *  JTTY, WSPR, NAVTEX and DSC, each a minute (WSPR two) of it, repeating.
 *
 *  The transmissions are encoded by the firmware's own code where it has a
 *  transmitter (Olivia's FEC, JTTY's packing and frames, the WSPR encoder,
 *  PSK31's varicode table), and for NAVTEX and DSC, which it only
 *  receives, as its test generators do (tests/navtex/sitorb_gen.c,
 *  tests/dsc/dsc_gen.c). Then each is played through digi_synth.h, the
 *  same code the simulator plays it with, with noise, into the firmware's
 *  own decoder (PSK31, Olivia, JTTY, NAVTEX, DSC; PSK31's with stand-ins
 *  for the DSP's audio hooks): the header is written only if every one
 *  decodes.
 *
 *    sim/tools/make-digi-traffic.sh
 *
 *  The traffic itself is the tables below.
 */

#include "digi_synth.h"

#include "dsc/dsc_decoder.h"
#include "dsp.h" /* the stand-in (make-digi-traffic.sh) */
#include "jtty/jtty_pack.h"
#include "jtty/jtty_proto.h"
#include "jtty/jtty_rx.h"
#include "navtex/decoder.h"
#include "navtex/sitorb.h"
#include "olivia.h"
#include "olivia_rx.h"
#include "psk_rx.h"
#include "psk_tx.h"
#include "wspr_encode.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* psk_tx.c's varicode table, taken out by make-digi-traffic.sh */
#include "psk_varicode.inc"

#define MAX_SYM 8192
#define MAX_TX  32

typedef struct {
    digi_tx_t tx;
    uint8_t   sym[MAX_SYM];
    int       channel;
} gen_tx_t;

static gen_tx_t txs[MAX_TX];
static int      ntx;

static gen_tx_t *new_tx(int channel, digi_kind_t kind, int level_db, float start, float baud, float spacing,
                        float f0, const char *text) {
    if (ntx == MAX_TX) {
        fprintf(stderr, "too many transmissions\n");
        exit(1);
    }
    gen_tx_t *g       = &txs[ntx++];
    g->channel        = channel;
    g->tx.kind        = (uint8_t)kind;
    g->tx.level_db    = (uint8_t)level_db;
    g->tx.start_s     = start;
    g->tx.baud        = baud;
    g->tx.spacing_hz  = spacing;
    g->tx.f0_hz       = f0;
    g->tx.text        = text;
    g->tx.nsym        = 0;
    g->tx.sym         = g->sym;
    return g;
}

static void put(gen_tx_t *g, uint8_t s) {
    if (g->tx.nsym >= MAX_SYM) {
        fprintf(stderr, "\"%s\" is too long\n", g->tx.text);
        exit(1);
    }
    g->sym[g->tx.nsym++] = s;
}

/* ---- The channels ------------------------------------------------------ */

enum { CH_PSK31, CH_OLIVIA, CH_JTTY, CH_WSPR, CH_NAVTEX, CH_DSC, CH_COUNT };

static const struct {
    const char *name, *enum_name;
    float       cycle_s;
} channels[CH_COUNT] = {
    {"PSK31", "DIGI_CH_PSK31", 60}, {"Olivia 32/1000", "DIGI_CH_OLIVIA", 60}, {"JTTY", "DIGI_CH_JTTY", 60},
    {"WSPR", "DIGI_CH_WSPR", 120},  {"NAVTEX", "DIGI_CH_NAVTEX", 60},         {"DSC", "DIGI_CH_DSC", 60},
};

/* ---- PSK31: 31.25 Bd, varicode, the receiver's default 1000 Hz ---------- */

static void psk_bit(gen_tx_t *g, int bit, int *sign) {
    /* a 0 is a phase reversal (through zero), a 1 none */
    put(g, (uint8_t)((bit ? 0 : 1) | (*sign < 0 ? 2 : 0)));
    if (!bit) *sign = -*sign;
}

static void psk31(float start, int level, const char *text) {
    gen_tx_t *g    = new_tx(CH_PSK31, DIGI_PSK, level, start, 31.25f, 0, 1000.0f, text);
    int       sign = 1;
    for (int i = 0; i < 32; i++) psk_bit(g, 0, &sign); /* preamble: reversals */
    for (const char *p = text; *p; p++) {
        const char *code = psk_varicode[(unsigned char)*p & 127];
        for (const char *b = code; *b; b++) psk_bit(g, *b == '1', &sign);
        psk_bit(g, 0, &sign); /* the gap between characters */
        psk_bit(g, 0, &sign);
    }
    for (int i = 0; i < 16; i++) psk_bit(g, 1, &sign); /* postamble: carrier */
}

/* ---- Olivia 32/1000, centred on the default 1500 Hz --------------------- */

#define OL_TONES 32
#define OL_BW    1000
#define OL_LOWER 1000.0 /* 1500 - 1000 / 2 */
#define OL_LEAD_BLOCKS 2

static float olivia_f0(void) {
    /* olivia_mod.c: tone t on FFT bin first_carrier + 4 t of a symbol_len
     * window, symbol_len = 4 * (8000 / bandwidth) * tones samples */
    double symbol_len = 4.0 * OL_TONES * 8000.0 / OL_BW;
    int    first      = (int)floor(OL_LOWER / 8000.0 * symbol_len + 0.5) + 2;
    return (float)(first * 8000.0 / symbol_len);
}

static void olivia(float start, int level, const char *text) {
    olivia_cfg_t cfg;
    olivia_cfg_init(&cfg, OL_TONES, OL_BW);
    gen_tx_t *g = new_tx(CH_OLIVIA, DIGI_FSK, level, start, (float)olivia_baud(&cfg),
                         (float)OL_BW / OL_TONES, olivia_f0(), text);
    /* Blocks of NULs before the text, for the receiver to find the
     * signal in (it shows nothing for them), and one after. */
    const int lead = OL_LEAD_BLOCKS, tail = 1;
    size_t    len  = strlen(text);
    size_t    nblk = (len + (size_t)cfg.bits - 1) / (size_t)cfg.bits;
    for (size_t b = 0; b < nblk + (size_t)(lead + tail); b++) {
        uint8_t chars[OLIVIA_MAX_BITS] = {0}, sym[OLIVIA_BLOCK_SYMBOLS];
        if (b >= (size_t)lead && b < (size_t)lead + nblk) {
            size_t i = (b - (size_t)lead) * (size_t)cfg.bits;
            for (int k = 0; k < cfg.bits && i + k < len; k++) chars[k] = (uint8_t)text[i + k] & 127;
        }
        olivia_encode_block(&cfg, chars, sym);
        for (int s = 0; s < OLIVIA_BLOCK_SYMBOLS; s++) put(g, olivia_symbol_to_tone(sym[s]));
    }
}

/* ---- JTTY: 4-GFSK, 31.25 Bd, frames back to back ----------------------- */

static void jtty(float start, int level, float f0, const char *text) {
    jtty_payload_t pl[JTTY_MAX_FRAMES];
    int            n = jtty_pack_text(text, pl, NULL, 0);
    if (n <= 0) {
        fprintf(stderr, "JTTY can't send \"%s\"\n", text);
        exit(1);
    }
    gen_tx_t *g = new_tx(CH_JTTY, DIGI_FSK, level, start, JTTY_BAUD, JTTY_BAUD, f0, text);
    for (int k = 0; k < n; k++) {
        uint8_t tones[JTTY_NSYM];
        jtty_frame_tones(pl[k], tones);
        for (int s = 0; s < JTTY_NSYM; s++) put(g, tones[s]);
    }
}

/* ---- WSPR: 162 4-FSK symbols, 12000 / 8192 Bd, from 1 s past even minutes */

static void wspr(int level, float centre, const char *call, const char *grid, int dbm, const char *text) {
    uint8_t sym[WSPR_SYMBOLS];
    if (wspr_encode(call, grid, dbm, sym) != 0) {
        fprintf(stderr, "WSPR can't send %s %s %d\n", call, grid, dbm);
        exit(1);
    }
    const float sp = 12000.0f / 8192.0f;
    gen_tx_t   *g  = new_tx(CH_WSPR, DIGI_FSK, level, 1.0f, sp, sp, centre - 1.5f * sp, text);
    for (int s = 0; s < WSPR_SYMBOLS; s++) put(g, sym[s]);
}

/* ---- NAVTEX: SITOR-B, 100 Bd, 170 Hz, 1000 Hz centre (as sitorb_gen.c) - */

static const char *const nav_code[35] = {
    "BBBYYYB", "YBYYBBB", "BYBBBYY", "BBYYBYB", "YBBYBYB", "BBYBBYY", "BYBYBBY", "BYYBYBB", "BYBBYYB",
    "BBBYBYY", "YBBBBYY", "BYBYYBB", "BYYBBBY", "BYYBBYB", "BYYYBBB", "BYBBYBY", "YBBBYBY", "BYBYBYB",
    "BBYBYYB", "YYBYBBB", "YBBBYYB", "YYBBBBY", "BBBYYBY", "YBYBBBY", "BBYBYBY", "BBYYYBB", "YYYBBBB",
    "YYBBYBB", "YBYBBYB", "YBBYBBY", "YYBBBYB", "YBYBYBB", "BBYYBBY", "BBBBYYY", "YBBYYBB",
};
enum { N_CR = 26, N_LF, N_LTRS, N_FIGS, N_SPACE, N_NUL, N_BETA, N_ALPHA, N_RQ };
static const char nav_figs[] = "-?:$3!&#8\0().,9014'57=2/6+";

static void navtex(float start, int level, const char *text) {
    int seq[4096], n = 0, figs = -1;
    for (int i = 0; i < 24; i++) seq[n++] = N_RQ; /* phasing */
    seq[n++] = N_CR;
    seq[n++] = N_LF;
    for (const char *p = text; *p && n < 4000; p++) {
        int c = (unsigned char)*p;
        if (c >= 'a' && c <= 'z') c -= 32;
        if (c == '\n') {
            seq[n++] = N_CR;
            seq[n++] = N_LF;
        } else if (c == ' ') {
            seq[n++] = N_SPACE;
        } else if (c >= 'A' && c <= 'Z') {
            if (figs != 0) seq[n++] = N_LTRS, figs = 0;
            seq[n++] = c - 'A';
        } else {
            for (int i = 0; i < 26; i++) {
                if (i != 9 && nav_figs[i] == c) {
                    if (figs != 1) seq[n++] = N_FIGS, figs = 1;
                    seq[n++] = i;
                    break;
                }
            }
        }
    }
    seq[n++] = N_CR;
    seq[n++] = N_LF;
    for (int i = 0; i < 12; i++) seq[n++] = N_ALPHA;

    /* tone 0 = Y (the lower), tone 1 = B */
    gen_tx_t *g = new_tx(CH_NAVTEX, DIGI_FSK, level, start, 100.0f, 170.0f, 1000.0f - 85.0f, text);
    for (int sl = 0; sl < 2 * n; sl++) {
        int m = sl / 2;
        /* DX m, then RX = DX of m - 2 (280 ms later); alpha during phasing */
        int code = (sl & 1) == 0 ? seq[m] : (m - 2 >= 24 ? seq[m - 2] : N_ALPHA);
        for (int b = 0; b < 7; b++) put(g, nav_code[code][b] == 'B');
    }
}

/* ---- DSC: ITU-R M.493, 100 Bd, 170 Hz, 1000 Hz centre (as dsc_gen.c) ---- */

static void dsc_char(gen_tx_t *g, int v) {
    int ones = 0;
    /* tone 1 = B = "0" (the higher), tone 0 = Y = "1" */
    for (int k = 0; k < 7; k++) {
        int b = (v >> k) & 1;
        put(g, (uint8_t)!b);
        ones += b;
    }
    int chk = 7 - ones;
    for (int k = 2; k >= 0; k--) put(g, (uint8_t)!((chk >> k) & 1));
}

static void dsc(float start, int level, const int *sym, int ns, const char *text) {
    int ecc = 0;
    for (int i = 0; i < ns; i++) ecc ^= sym[i];
    int dx[128], ndx = 0;
    dx[ndx++] = sym[0];
    for (int i = 0; i < ns - 1; i++) dx[ndx++] = sym[i];
    dx[ndx++] = sym[ns - 1];
    dx[ndx++] = ecc;
    dx[ndx++] = sym[ns - 1];
    dx[ndx++] = sym[ns - 1];

    gen_tx_t *g = new_tx(CH_DSC, DIGI_FSK, level, start, 100.0f, 170.0f, 1000.0f - 85.0f, text);
    for (int i = 0; i < 200; i++) put(g, (uint8_t)!(i & 1)); /* dot pattern */
    for (int k = 0; k < 6; k++) {
        dsc_char(g, 125);
        dsc_char(g, 111 - k);
    }
    for (int k = 0; k < ndx + 2; k++) {
        dsc_char(g, k < ndx ? dx[k] : 117);
        int r = k - 2;
        dsc_char(g, r < 0 ? 105 - (r + 2) : (r < ndx ? dx[r] : 117));
    }
}

/* ---- The traffic -------------------------------------------------------- */

static void traffic(void) {
    /* PSK31, on the receiver's 1000 Hz: a CQ, the answer, the reply */
    psk31(1.0f, 20, "CQ CQ CQ de VE3SIM VE3SIM pse k\n");
    psk31(20.0f, 17, "VE3SIM de K1SIM K1SIM kn\n");
    psk31(33.0f, 20, "K1SIM de VE3SIM ur rst 599 599 name Sim qth Ottawa btu kn\n");

    /* Olivia 32/1000 on 1500 Hz: a CQ and the answer. Seconds of silence
     * between them, as on the air: the receiver lets go of a signal after
     * three bad blocks (6 s) before it looks for the next. */
    olivia(1.0f, 20, "CQ CQ DE VE3SIM VE3SIM K\r\n");
    olivia(28.0f, 17, "VE3SIM DE G4SIM UR 599 BK\r\n");

    /* JTTY: a CQ on 1500 Hz answered on 1800 */
    jtty(2.0f, 20, 1500.0f, "CQ VE3SIM FN25");
    jtty(16.0f, 16, 1800.0f, "VE3SIM K1SIM FN42");
    jtty(30.0f, 20, 1500.0f, "K1SIM VE3SIM GOOD SIGNAL HERE 73");

    /* WSPR, every even minute */
    wspr(18, 1440.0f, "VE3SIM", "FN25", 37, "VE3SIM FN25 37");
    wspr(14, 1500.0f, "K1SIM", "FN42", 30, "K1SIM FN42 30");
    wspr(10, 1560.0f, "G4SIM", "IO91", 23, "G4SIM IO91 23");

    /* NAVTEX: a weather forecast */
    navtex(2.0f, 22,
           "ZCZC XE01\nNAVTEX X6100 SIMULATOR\nWEATHER FORECAST: WIND SW 4, SEA SLIGHT, VISIBILITY GOOD.\nNNNN");

    /* DSC: a ship (316012345) calls a coast station (003160001): a test
     * call, safety category, acknowledgement asked for */
    static const int call[] = {120, 0, 31, 60, 0, 10, 108, 31, 60, 12, 34, 50, 118, 126,
                               126, 126, 126, 126, 126, 126, 117};
    dsc(5.0f, 22, call, (int)(sizeof(call) / sizeof(call[0])), "test call: ship 316012345 to coast 003160001");
}

/* ---- Checking it with the firmware's decoders --------------------------- */

static uint64_t rng = 88172645463325252ull;
static double   grand(void) {
    double u[2];
    for (int i = 0; i < 2; i++) {
        rng ^= rng << 13;
        rng ^= rng >> 7;
        rng ^= rng << 17;
        u[i] = ((rng >> 11) + 0.5) / 9007199254740992.0;
    }
    return sqrt(-2 * log(u[0])) * cos(2 * M_PI * u[1]);
}

/* A channel's transmissions as the simulator plays them, `rate` Hz, a
 * cycle long, at the given SNR in 2500 Hz for level 20. */
static float *render(int channel, int rate, double snr_db, int *n_out) {
    int    n   = (int)(channels[channel].cycle_s * rate);
    float *out = calloc((size_t)n, sizeof(float));
    double sigma = sqrt(0.5 / pow(10, snr_db / 10) * (rate / 2.0) / 2500.0) * 0.1;
    double ph[MAX_TX] = {0};
    for (int i = 0; i < n; i++) {
        double t = (double)i / rate, v = sigma * grand();
        for (int k = 0; k < ntx; k++) {
            double f;
            float  a;
            if (txs[k].channel != channel || !digi_eval(&txs[k].tx, t, &f, &a)) continue;
            ph[k] += 2 * M_PI * f / rate;
            v += 0.1 * pow(10, (txs[k].tx.level_db - 20) / 20.0) * a * sin(ph[k]);
        }
        out[i] = (float)v;
    }
    *n_out = n;
    return out;
}

static char got[8192];
static void got_add(const char *s) {
    strncat(got, s, sizeof(got) - strlen(got) - 1);
}
static void olivia_cb(void *user, const uint8_t *c, int n) {
    (void)user;
    for (int i = 0; i < n; i++) {
        char s[2] = {(char)c[i], 0};
        if (c[i]) got_add(s);
    }
}
static void jtty_cb(const jtty_msg_t *m, void *ctx) {
    (void)ctx;
    if (m->done) {
        got_add(m->text);
        got_add("|");
    }
}
static void navtex_cb(int c, int q, void *user) {
    (void)user;
    if (q == NAVTEX_Q_EVENT) return;
    char s[2] = {(char)c, 0};
    got_add(s);
}
static void dsc_cb(const dsc_message_t *m, void *user) {
    (void)user;
    char s[16];
    for (int i = 0; i < m->n; i++) {
        snprintf(s, sizeof(s), "%d ", m->sym[i]);
        got_add(s);
    }
    got_add("|");
}

/* What psk_rx.c needs from the rest of the GUI. */
uint32_t dsp_audio_subscribe_float(audio_float_cb_t cb, uint32_t rate) {
    (void)cb;
    (void)rate;
    return 1;
}
void dsp_audio_set_active(uint32_t id, bool active) {
    (void)id;
    (void)active;
}
const char *psk_tx_varicode(unsigned char c) {
    return c < 128 ? psk_varicode[c] : NULL;
}
uint16_t psk_tx_get_center(void) {
    return 1000;
}
static void psk_cb(char c) {
    char s[2] = {c, 0};
    got_add(s);
}

static int expect(const char *mode, const char *want) {
    /* the receivers' own spacing and case: letters and digits must match */
    char a[4096] = "", b[4096] = "";
    int  na = 0, nb = 0;
    for (const char *p = got; *p && na < 4000; p++)
        if ((*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9')) a[na++] = *p;
        else if (*p >= 'a' && *p <= 'z') a[na++] = (char)(*p - 32);
    for (const char *p = want; *p && nb < 4000; p++)
        if ((*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9')) b[nb++] = *p;
        else if (*p >= 'a' && *p <= 'z') b[nb++] = (char)(*p - 32);
    a[na] = b[nb] = 0;
    bool ok = strstr(a, b) != NULL;
    fprintf(stderr, "%-7s %s: \"%s\"\n", mode, ok ? "decoded" : "NOT DECODED", want);
    if (!ok) fprintf(stderr, "        got: %s\n", got);
    return ok ? 0 : 1;
}

static int check(void) {
    int    bad = 0, n;
    float *x;

    /* PSK31, 12 kHz */
    x = render(CH_PSK31, PSK_RX_RATE, 10, &n);
    psk_rx_init();
    psk_rx_set_text_cb(psk_cb);
    psk_rx_set_active(true);
    got[0] = 0;
    for (int i = 0; i < n; i += 600) psk_rx_put_audio_samples((size_t)(n - i < 600 ? n - i : 600), x + i);
    psk_rx_set_active(false);
    free(x);
    for (int k = 0; k < ntx; k++)
        if (txs[k].channel == CH_PSK31) bad += expect("PSK31", txs[k].tx.text);

    /* Olivia, at 8 kHz as the radio's receiver */
    x = render(CH_OLIVIA, 8000, 10, &n);
    olivia_rx_t orx;
    olivia_rx_init(&orx, OL_TONES, OL_BW, 8000, OL_LOWER, 4);
    olivia_rx_set_callback(&orx, olivia_cb, NULL);
    got[0] = 0;
    olivia_rx_process(&orx, x, n);
    float pad[8000] = {0};
    for (int i = 0; i < 4; i++) olivia_rx_process(&orx, pad, 8000);
    olivia_rx_free(&orx);
    free(x);
    for (int k = 0; k < ntx; k++)
        if (txs[k].channel == CH_OLIVIA) bad += expect("Olivia", txs[k].tx.text);

    /* JTTY, 12 kHz */
    x = render(CH_JTTY, JTTY_RATE, 10, &n);
    jtty_rx_t *jrx = jtty_rx_create(jtty_cb, NULL);
    jtty_rx_set_band(jrx, 200, 2700);
    got[0] = 0;
    for (int i = 0; i < n; i += 1200) {
        jtty_rx_feed(jrx, x + i, n - i < 1200 ? n - i : 1200);
        while (jtty_rx_poll(jrx) > 0) {
        }
    }
    float z[1200] = {0};
    for (int i = 0; i < 60; i++) {
        jtty_rx_feed(jrx, z, 1200);
        while (jtty_rx_poll(jrx) > 0) {
        }
    }
    jtty_rx_destroy(jrx);
    free(x);
    for (int k = 0; k < ntx; k++)
        if (txs[k].channel == CH_JTTY) bad += expect("JTTY", txs[k].tx.text);

    /* NAVTEX, 12 kHz */
    x = render(CH_NAVTEX, 12000, 10, &n);
    sitorb_t *nrx = sitorb_create(12000, 1000, 0);
    sitorb_set_callback(nrx, navtex_cb, NULL);
    got[0] = 0;
    sitorb_process(nrx, x, (unsigned)n);
    sitorb_destroy(nrx);
    free(x);
    for (int k = 0; k < ntx; k++)
        if (txs[k].channel == CH_NAVTEX) bad += expect("NAVTEX", txs[k].tx.text);

    /* DSC, 12 kHz: the symbols of the call */
    x = render(CH_DSC, 12000, 10, &n);
    dsc_decoder_t *drx = dsc_decoder_create(12000, dsc_cb, NULL);
    got[0] = 0;
    dsc_decoder_process(drx, x, n);
    dsc_decoder_flush(drx);
    dsc_decoder_destroy(drx);
    free(x);
    bad += expect("DSC", "120 0 31 60 0 10 108 31 60 12 34 50 118 126");
    return bad;
}

/* ---- The header --------------------------------------------------------- */

/* Every transmission ends within its cycle, and two on one frequency
 * never overlap. */
static int timing(void) {
    int bad = 0;
    for (int a = 0; a < ntx; a++) {
        const digi_tx_t *x   = &txs[a].tx;
        double           end = x->start_s + x->nsym / x->baud;
        fprintf(stderr, "%-7s %5.1f-%5.1f s  %s\n", channels[txs[a].channel].name, x->start_s, end, x->text);
        if (end > channels[txs[a].channel].cycle_s - 0.5) {
            fprintf(stderr, "        runs past the end of the cycle\n");
            bad++;
        }
        for (int b = 0; b < a; b++) {
            const digi_tx_t *y = &txs[b].tx;
            if (txs[b].channel != txs[a].channel || fabs(y->f0_hz - x->f0_hz) > 1.0) continue;
            if (x->start_s < y->start_s + y->nsym / y->baud && y->start_s < end) {
                fprintf(stderr, "        overlaps \"%s\"\n", y->text);
                bad++;
            }
        }
    }
    return bad;
}

int main(int argc, char **argv) {
    traffic();
    if (timing() != 0) {
        fprintf(stderr, "digi_traffic_gen: the traffic doesn't fit; no header written\n");
        return 1;
    }
    if (check() != 0) {
        fprintf(stderr, "digi_traffic_gen: not everything decodes; no header written\n");
        return 1;
    }
    FILE *f = argc > 1 ? fopen(argv[1], "w") : stdout;
    if (!f) return 1;
    fprintf(f, "/*\n"
               " * Generated by sim/tools/digi_traffic_gen.c with the firmware's own\n"
               " * encoders, and checked with its decoders: PSK31, Olivia, JTTY, WSPR,\n"
               " * NAVTEX and DSC traffic. Don't edit; change the traffic there and run\n"
               " * sim/tools/make-digi-traffic.sh.\n"
               " */\n\n#pragma once\n\n#include \"digi_synth.h\"\n\n");
    fprintf(f, "enum {");
    for (int c = 0; c < CH_COUNT; c++) fprintf(f, " %s,", channels[c].enum_name);
    fprintf(f, " DIGI_CH_COUNT };\n\n");
    for (int k = 0; k < ntx; k++) {
        fprintf(f, "static const uint8_t digi_sym_%d[%u] = {", k, txs[k].tx.nsym);
        for (uint32_t s = 0; s < txs[k].tx.nsym; s++) fprintf(f, "%s%s%u", s ? "," : "", s % 40 ? "" : "\n    ", txs[k].sym[s]);
        fprintf(f, "\n};\n");
    }
    /* by channel */
    fprintf(f, "\nstatic const digi_tx_t digi_txs[] = {\n");
    int first[CH_COUNT], count[CH_COUNT], idx = 0;
    for (int c = 0; c < CH_COUNT; c++) {
        first[c] = idx;
        count[c] = 0;
        for (int k = 0; k < ntx; k++) {
            if (txs[k].channel != c) continue;
            const digi_tx_t *t = &txs[k].tx;
            char             esc[512];
            int              e = 0;
            for (const char *p = t->text; *p && e < 500; p++) {
                if (*p == '\n') esc[e++] = '\\', esc[e++] = 'n';
                else if (*p == '\r') esc[e++] = '\\', esc[e++] = 'r';
                else if (*p == '"' || *p == '\\') esc[e++] = '\\', esc[e++] = *p;
                else esc[e++] = *p;
            }
            esc[e] = 0;
            fprintf(f, "    { %s, %u, %.3ff, %.6ff, %.6ff, %.6ff, %u, digi_sym_%d,\n      \"%s\" },\n",
                    t->kind == DIGI_PSK ? "DIGI_PSK" : "DIGI_FSK", t->level_db, t->start_s, t->baud,
                    t->spacing_hz, t->f0_hz, t->nsym, k, esc);
            count[c]++;
            idx++;
        }
    }
    fprintf(f, "};\n\nstatic const digi_channel_t digi_channels[DIGI_CH_COUNT] = {\n");
    for (int c = 0; c < CH_COUNT; c++)
        fprintf(f, "    { \"%s\", %.1ff, %d, %d },\n", channels[c].name, channels[c].cycle_s, first[c], count[c]);
    fprintf(f, "};\n");
    if (f != stdout) fclose(f);
    return 0;
}
