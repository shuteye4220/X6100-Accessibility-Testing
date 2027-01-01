/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 *
 *  X6100 simulator: checks the simulated BASE's receiver audio with the
 *  firmware's own decoders, the way its apps hear it. The simulated BASE
 *  (sim/arm/mock, built for this PC) is tuned like the app, run for a
 *  cycle of its traffic on a clock of its own (faster than real time),
 *  and what the codec would capture goes into the decoder.
 *
 *    sim/tools/check-mock-traffic.sh
 *
 *  Prints what each decoder read; the script compares it.
 */

#define _GNU_SOURCE

#include "aether_radio/x6100_control/control.h"
#include "aether_radio/x6100_control/low/flow.h"
#include "sim_base.h"

#include "dsc/dsc_decoder.h"
#include "dsp.h"
#include "jtty/jtty_rx.h"
#include "navtex/decoder.h"
#include "navtex/sitorb.h"
#include "olivia_rx.h"
#include "psk_rx.h"
#include "psk_tx.h"
#include "fst4w_decode.h"
#include "sstv/decoder.h"
#include "sstv/vis.h"
#include "wefax/decoder.h"
#include "wspr_demod.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "psk_varicode.inc"

/* ---- A clock of its own --------------------------------------------- */

/* Starts on an even minute, so the cycles begin with the run. */
static double vclock = 1798524000.0; /* 2026-12-29 06:00:00 UTC */

int clock_gettime(clockid_t clk, struct timespec *ts) {
    (void)clk;
    ts->tv_sec  = (time_t)vclock;
    ts->tv_nsec = (long)((vclock - (double)ts->tv_sec) * 1e9);
    return 0;
}

int clock_nanosleep(clockid_t clk, int flags, const struct timespec *t, struct timespec *rem) {
    (void)clk;
    (void)rem;
    double v = t->tv_sec + t->tv_nsec * 1e-9;
    if (flags & TIMER_ABSTIME) {
        if (v > vclock) vclock = v;
    } else {
        vclock += v;
    }
    return 0;
}

int usleep(useconds_t us) {
    vclock += us * 1e-6;
    return 0;
}

/* base_audio.c's job is the PC's sound server; here, this collects it. */
bool sim_audio_start(void) {
    return true;
}

static float *audio;
static size_t naudio, cap;

static void on_audio(const int16_t *rx, const int16_t *spk, size_t n, void *user) {
    (void)spk;
    (void)user;
    if (naudio + n > cap) {
        cap   = (naudio + n) * 2;
        audio = realloc(audio, cap * sizeof(float));
    }
    for (size_t i = 0; i < n; i++) audio[naudio++] = rx[i] / 32768.0f;
}

/* 48 kHz to rate (12000 or 8000): already filtered to the 3 kHz passband */
static float *resample(int rate, int *n_out) {
    int    step = 48000 / rate;
    int    n    = (int)(naudio / (size_t)step);
    float *y    = malloc((size_t)n * sizeof(float));
    for (int i = 0; i < n; i++) {
        float s = 0;
        for (int k = 0; k < step; k++) s += audio[(size_t)i * step + k];
        y[i] = s / step;
    }
    *n_out = n;
    return y;
}

static void listen(uint32_t dial, double seconds) {
    naudio = 0;
    x6100_control_vfo_mode_set(X6100_VFO_A, x6100_mode_usb);
    x6100_control_vfo_freq_set(X6100_VFO_A, dial);
    x6100_flow_restart();
    x6100_flow_t pack;
    for (double t = 0; t < seconds; t += 0.035) x6100_flow_read(&pack);
}

/* ---- The decoders' output ----------------------------------------------- */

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

static void out_char(int c) {
    if (c == '\r') return;
    putchar(c == '\n' ? '|' : c);
}
static void psk_cb(char c) {
    out_char(c);
}
static void olivia_cb(void *u, const uint8_t *c, int n) {
    (void)u;
    for (int i = 0; i < n; i++)
        if (c[i]) out_char(c[i]);
}
static void jtty_cb(const jtty_msg_t *m, void *u) {
    (void)u;
    if (m->done) printf("%s|", m->text);
}
static void navtex_cb(int c, int q, void *u) {
    (void)u;
    if (q != NAVTEX_Q_EVENT) out_char(c);
}
static void wspr_cb(const wspr_candidate_t *c, const char *call, const char *loc, int dbm, int errors, void *u) {
    (void)c;
    (void)errors;
    (void)u;
    printf("%s %s %d|", call, loc, dbm);
}
static void fst4w_cb(const fst4w_spot_t *sp, void *ctx) {
    (void)ctx;
    printf("FST4W %s %s %d|", sp->call, sp->grid, sp->dbm);
}
static int  fax_rows, fax_dark;
static void fax_cb(const uint8_t *row, unsigned w, unsigned nr, void *u) {
    (void)nr;
    (void)u;
    fax_rows++;
    for (unsigned i = 0; i < w; i++) fax_dark += row[i] < 128;
}
static void dsc_cb(const dsc_message_t *m, void *u) {
    (void)u;
    for (int i = 0; i < m->n; i++) printf("%d ", m->sym[i]);
    printf("%s|", m->verified ? "verified" : "unverified");
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: mock_check psk|olivia|jtty|wspr|navtex|dsc|sstv|wefax\n");
        return 2;
    }
    const char *mode = argv[1];
    x6100_control_init();
    x6100_control_rfg_set(64);
    x6100_sim_audio_subscribe(on_audio, NULL);
    x6100_flow_init();

    int    n;
    float *x;
    if (!strcmp(mode, "psk")) {
        listen(14070000, 60);
        x = resample(PSK_RX_RATE, &n);
        psk_rx_init();
        psk_rx_set_text_cb(psk_cb);
        psk_rx_set_active(true);
        for (int i = 0; i < n; i += 600) psk_rx_put_audio_samples((size_t)(n - i < 600 ? n - i : 600), x + i);
    } else if (!strcmp(mode, "olivia")) {
        listen(14071000, 60);
        x = resample(8000, &n);
        olivia_rx_t rx;
        olivia_rx_init(&rx, 32, 1000, 8000, 1000.0, 4);
        olivia_rx_set_callback(&rx, olivia_cb, NULL);
        olivia_rx_process(&rx, x, n);
    } else if (!strcmp(mode, "jtty")) {
        listen(14090000, 60);
        x = resample(12000, &n);
        jtty_rx_t *rx = jtty_rx_create(jtty_cb, NULL);
        jtty_rx_set_band(rx, 200, 2700);
        for (int i = 0; i < n; i += 1200) {
            jtty_rx_feed(rx, x + i, n - i < 1200 ? n - i : 1200);
            while (jtty_rx_poll(rx) > 0) {
            }
        }
        jtty_rx_destroy(rx);
    } else if (!strcmp(mode, "wspr")) {
        listen(14095600, 116);
        x = resample(WSPR_DEMOD_RATE, &n);
        wspr_bb_t bb;
        wspr_bb_init(&bb, 1500.0);
        long   cap = n / WSPR_DECIM + 16;
        float *re = malloc((size_t)cap * sizeof(float)), *im = malloc((size_t)cap * sizeof(float));
        long   nb = wspr_bb_process(&bb, x, n, re, im, cap);
        /* half a symbol before 1 s in, as the radio's worker */
        long   off = (long)((1.0 - 0.5 * WSPR_SYMBOL_SAMPLES / (double)WSPR_DEMOD_RATE) * WSPR_WORK_RATE);
        wspr_demod_decode_all(re + off, im + off, nb - off, 1500.0, 100.0, 10, wspr_cb, NULL, NULL);
        fst4w_decode(re, im, nb, 1500.0, fst4w_cb, NULL, NULL);
    } else if (!strcmp(mode, "sstv")) {
        listen(14230000, 60);
        x = resample(SSTV_SAMPLE_RATE, &n);
        static uint8_t    rgb[SSTV_MAX_W * SSTV_MAX_H * 3];
        sstv_info_t       info = {0};
        sstv_vis_result_t vr;
        /* the VIS header at 5 s: as the app, in a block of 2 s from the
         * leader's start (there is no more to this check than the header
         * and that the picture decodes; the generator compares it) */
        bool found = false;
        for (double t0 = 3.0; t0 < 6.0 && !found; t0 += 0.05)
            found = sstv_vis_detect(x + (long)(t0 * SSTV_SAMPLE_RATE), 2 * SSTV_SAMPLE_RATE, &info, &vr);
        if (found) {
            int  rc  = sstv_decode_samples(x + 4 * SSTV_SAMPLE_RATE, n - 4 * SSTV_SAMPLE_RATE, info.mode, rgb, &info);
            long lit = 0;
            for (int i = 0; i < SSTV_ROBOT36_W * SSTV_ROBOT36_H * 3; i++) lit += rgb[i] > 128;
            printf("SSTV %s %s|", info.name, rc >= 0 && lit > 10000 ? "PICTURE" : "NO PICTURE");
        }
    } else if (!strcmp(mode, "wefax")) {
        listen(9108500, 120);
        x = resample(WEFAX_SAMPLE_RATE, &n);
        wefax_decoder_t *fx = wefax_decoder_create();
        wefax_decoder_set_mode(fx, WEFAX_MODE_AUTO);
        wefax_decoder_set_row_callback(fx, fax_cb, NULL);
        bool stop = false;
        for (int i = 0; i < n; i += 1200) {
            wefax_decoder_process(fx, x + i, (unsigned)(n - i < 1200 ? n - i : 1200));
            stop |= wefax_decoder_auto_stop_detected(fx);
        }
        printf("WEFAX %s %s|", fax_rows >= 156 ? "CHART" : "NO CHART", stop ? "STOP" : "NO STOP");
    } else if (!strcmp(mode, "navtex")) {
        listen(517000, 60);
        x = resample(12000, &n);
        sitorb_t *rx = sitorb_create(12000, 1000, 0);
        sitorb_set_callback(rx, navtex_cb, NULL);
        sitorb_process(rx, x, (unsigned)n);
    } else if (!strcmp(mode, "dsc")) {
        listen(8413500, 60);
        x = resample(12000, &n);
        dsc_decoder_t *rx = dsc_decoder_create(12000, dsc_cb, NULL);
        dsc_decoder_process(rx, x, n);
        dsc_decoder_flush(rx);
    } else {
        fprintf(stderr, "mock_check: unknown mode %s\n", mode);
        return 2;
    }
    putchar('\n');
    return 0;
}
