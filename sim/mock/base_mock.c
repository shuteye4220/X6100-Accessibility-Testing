/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  X6100 desktop simulator: a stand-in for the BASE board.
 *
 *  Replaces the low layer of the Aether X6100 Control library (I2C
 *  registers, the UART sample flow and the GPIO pins). The library's own
 *  high-level control.c is compiled unchanged on top of this, so every
 *  x6100_control_*_set() call the GUI makes lands in the same register
 *  array it would on the radio.
 *
 *  The flow side makes up what a patched BASE (R2RFE r13) would send: a
 *  packet of IQ samples of the 100 kHz wide slice of the band around the
 *  VFO (narrower when zoomed: the BASE decimates) every 35 ms, with the
 *  frequency it is centred on, plus the power, TX and ATU flags. The bands have some simulated activity (FT8,
 *  CW, SSB, WWV) so the spectrum, waterfall and S-meter have something to
 *  show, and PTT, ATU tuning and SWR scans behave plausibly.
 */

#define _GNU_SOURCE

#include "aether_radio/x6100_control/low/control.h"
#include "aether_radio/x6100_control/low/flow.h"
#include "aether_radio/x6100_control/low/gpio.h"
#include "aether_radio/x6100_control/low/fw_upgrade.h"

#include <complex.h>
#include <math.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

/* ------------------------------------------------------------------ */
/* Registers (stands in for the I2C link)                             */
/* ------------------------------------------------------------------ */

static uint32_t         regs[x6100_last + 1];
static uint8_t          cur_band = 0;
static pthread_mutex_t  i2c_mutex = PTHREAD_MUTEX_INITIALIZER;

/* A patched BASE, the latest public R2RFE release: the GUI then gets the
 * flow's centre frequency and decimation, and the bf16 sample format. */
static const char       fw_version[] = "V1.1.9 Sep 30 2025,r13 (X6100 simulator)";
static x6100_base_ver_t base_ver = { 1, 1, 9, 13 };

static uint32_t reg_get(x6100_cmd_enum_t cmd) {
    uint32_t v;
    pthread_mutex_lock(&i2c_mutex);
    v = regs[cmd];
    pthread_mutex_unlock(&i2c_mutex);
    return v;
}

bool x6100_control_init() {
    pthread_mutex_lock(&i2c_mutex);
    memset(regs, 0, sizeof(regs));

    /* Same power-on defaults as the real library sends to the BASE. */
    regs[x6100_vfoa_ham_band] = 1;
    regs[x6100_vfoa_freq] = 14074000;
    regs[x6100_vfoa_mode] = x6100_mode_usb;
    regs[x6100_vfoa_agc] = x6100_agc_auto;
    regs[x6100_vfob_ham_band] = 1;
    regs[x6100_vfob_freq] = 14074000;
    regs[x6100_vfob_mode] = x6100_mode_usb;
    regs[x6100_vfob_agc] = x6100_agc_auto;
    regs[x6100_vi_vm] = 0x00000100;
    regs[x6100_rfg_txpwr] = (10 << 8) | 64;
    regs[x6100_agcknee_agcslope_agchang] = 0x000006C4;
    regs[x6100_agctime] = 500;
    regs[x6100_filter1_low] = 50;
    regs[x6100_filter1_high] = 2950;
    regs[x6100_filter2_low] = 50;
    regs[x6100_filter2_high] = 2950;
    regs[x6100_pwrsync] = 2000000;
    regs[x6100_last] = 0x100001;
    pthread_mutex_unlock(&i2c_mutex);

    printf("BASE version: %s\n", fw_version);
    return true;
}

bool x6100_control_cmd(x6100_cmd_enum_t cmd, uint32_t arg) {
    if ((unsigned)cmd > x6100_last) {
        return false;
    }
    pthread_mutex_lock(&i2c_mutex);
    regs[cmd] = arg;
    pthread_mutex_unlock(&i2c_mutex);
    return true;
}

uint32_t x6100_control_get(x6100_cmd_enum_t cmd) {
    if ((unsigned)cmd > x6100_last) {
        return 0;
    }
    return reg_get(cmd);
}

void x6100_control_idle() {
}

char *x6100_control_get_fw_version_str() {
    return (char *)fw_version;
}

x6100_base_ver_t x6100_control_get_base_ver() {
    return base_ver;
}

void i2c_lock() {
    pthread_mutex_lock(&i2c_mutex);
}

void i2c_unlock() {
    pthread_mutex_unlock(&i2c_mutex);
}

/* Same band table as the real library: the BASE switches its band-pass
 * filters by this index. */
static uint8_t band_index(uint32_t f) {
    static const uint32_t edges[] = {
        1800000, 2000001, 3500000, 4000001, 5330500, 5405001, 7000000,
        7300001, 10100000, 10150001, 14000000, 14350001, 18068000,
        18168001, 21000000, 21450001, 24890000, 24990001, 28000000,
        29700001, 50000000, 54000001
    };
    uint8_t i = 0;
    while (i < sizeof(edges) / sizeof(edges[0]) && f >= edges[i]) {
        i++;
    }
    return i;
}

bool x6100_control_set_band(uint32_t freq) {
    uint8_t band = band_index(freq);

    if (band != cur_band) {
        cur_band = band;
        x6100_vi_vm_t val = { x6100_control_get(x6100_vi_vm) };
        val.v.band_id = band;
        x6100_control_cmd(x6100_vi_vm, val.i);
        return true;
    }
    return false;
}

/* ------------------------------------------------------------------ */
/* GPIO                                                               */
/* ------------------------------------------------------------------ */

int x6100_pin_wifi      = 0;
int x6100_pin_usb       = 1;
int x6100_pin_light     = 2;
int x6100_pin_morse_key = 3;
int x6100_pin_bb_reset  = 4;

static volatile int morse_key_level = 1;   /* 1 = key up */

bool x6100_gpio_init() {
    return true;
}

void x6100_gpio_set(int pin, int value) {
    if (pin == x6100_pin_morse_key) {
        morse_key_level = value;
    }
}

/* ------------------------------------------------------------------ */
/* BASE firmware upgrade: never on a PC                               */
/* ------------------------------------------------------------------ */

bool x6100_base_firmware_upgrade(const char *path, x6100_fw_upgrade_cb notify_cb) {
    (void)path;
    (void)notify_cb;
    fprintf(stderr, "x6100-sim: BASE firmware upgrade is not available in the simulator\n");
    return false;
}

/* ------------------------------------------------------------------ */
/* Power off: the library signals init (pid 1). Here it closes the     */
/* simulator instead. control.c is compiled with kill() routed here.  */
/* ------------------------------------------------------------------ */

int x6100_sim_kill(pid_t pid, int sig) {
    (void)sig;
    if (pid == 1) {
        fprintf(stderr, "x6100-sim: power off\n");
        return raise(SIGTERM);
    }
    return -1;
}

/* ------------------------------------------------------------------ */
/* Simulated band activity                                            */
/* ------------------------------------------------------------------ */

#define FULL_RATE       100000.0    /* IQ rate with no zoom */
#define PACKET_MS       35
#define MAX_SAMPLES     1024        /* bf16 packet */

/* A bf16 packet carries twice the samples in the same space. */
_Static_assert(sizeof(((x6100_flow_t *)0)->samples) == MAX_SAMPLES * 2 * sizeof(uint16_t),
               "flow packet sample area size");

typedef enum { SIG_FT8, SIG_CW, SIG_SSB, SIG_WWV, SIG_CARRIER } sig_type_t;

typedef struct {
    double      freq;       /* Hz, absolute (FT8: audio 0 Hz point = dial) */
    sig_type_t  type;
    float       level_db;   /* relative to the noise floor */
    const char *text;       /* CW message */
    uint32_t    seed;
    double      phase;
} sim_signal_t;

static sim_signal_t signals[] = {
    /* 20 m */
    { 14074000, SIG_FT8, 22, NULL, 1 },
    { 14025500, SIG_CW, 30, "CQ CQ DE VE3SIM VE3SIM K", 2 },
    { 14031200, SIG_CW, 18, "TEST DE K1SIM K1SIM", 3 },
    { 14205000, SIG_SSB, 32, NULL, 4 },
    { 14230000, SIG_SSB, 24, NULL, 5 },
    { 14100000, SIG_CARRIER, 14, NULL, 6 },   /* NCDXF beacon slot */
    /* 40 m */
    { 7074000, SIG_FT8, 26, NULL, 7 },
    { 7030000, SIG_CW, 28, "CQ CQ DE VA3SIM VA3SIM K", 8 },
    { 7150000, SIG_SSB, 34, NULL, 9 },
    { 7188000, SIG_SSB, 22, NULL, 10 },
    /* 80 m */
    { 3573000, SIG_FT8, 24, NULL, 11 },
    { 3540000, SIG_CW, 26, "CQ DE W2SIM W2SIM K", 12 },
    { 3750000, SIG_SSB, 30, NULL, 13 },
    /* 30, 17, 15, 12, 10 m FT8 */
    { 10136000, SIG_FT8, 20, NULL, 14 },
    { 18100000, SIG_FT8, 18, NULL, 15 },
    { 21074000, SIG_FT8, 18, NULL, 16 },
    { 24915000, SIG_FT8, 14, NULL, 17 },
    { 28074000, SIG_FT8, 16, NULL, 18 },
    { 21025000, SIG_CW, 20, "CQ CQ DE VE7SIM K", 19 },
    { 28400000, SIG_SSB, 20, NULL, 20 },
    /* WWV */
    { 5000000, SIG_WWV, 36, NULL, 21 },
    { 10000000, SIG_WWV, 34, NULL, 22 },
    { 15000000, SIG_WWV, 28, NULL, 23 },
};

#define NUM_SIGNALS (sizeof(signals) / sizeof(signals[0]))

/* Small fast PRNG, good enough for noise. */
static uint32_t rng_state = 0x6100A5A5u;

static inline uint32_t xorshift32(uint32_t *s) {
    uint32_t x = *s;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *s = x;
    return x;
}

static inline float urand(uint32_t *s) {
    return (xorshift32(s) >> 8) * (1.0f / 16777216.0f);
}

/* Approximate gaussian: sum of 4 uniforms (Irwin-Hall), cheap and fine
 * for a noise floor. Variance of the sum is 4/12, so scale by sqrt(3). */
static inline float grand(uint32_t *s) {
    return (urand(s) + urand(s) + urand(s) + urand(s) - 2.0f) * 1.7320508f;
}

static double now_s(void) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    return ts.tv_sec + ts.tv_nsec * 1e-9;
}

/* Morse code, ITU, for the characters the CW messages use. */
static const char *morse_for(char c) {
    static const char *letters[] = {
        ".-", "-...", "-.-.", "-..", ".", "..-.", "--.", "....", "..", ".---",
        "-.-", ".-..", "--", "-.", "---", ".--.", "--.-", ".-.", "...", "-",
        "..-", "...-", ".--", "-..-", "-.--", "--.."
    };
    static const char *digits[] = {
        "-----", ".----", "..---", "...--", "....-", ".....", "-....", "--...",
        "---..", "----."
    };
    if (c >= 'A' && c <= 'Z') return letters[c - 'A'];
    if (c >= '0' && c <= '9') return digits[c - '0'];
    if (c == '/') return "-..-.";
    return NULL;
}

/* Is a CW station's key down at time t? 20 wpm (60 ms dot), the message
 * repeats with a few seconds' gap. Units: dot 1, dash 3, intra 1,
 * letter gap 3, word gap 7. */
static bool cw_key_down(const char *text, double t) {
    const double dot = 0.060;
    int units = 0;

    /* Length of the whole message in units. */
    for (const char *p = text; *p; p++) {
        if (*p == ' ') { units += 4; continue; }   /* 3 already after letter */
        const char *m = morse_for(*p);
        if (!m) continue;
        for (const char *e = m; *e; e++) units += (*e == '-' ? 3 : 1) + 1;
        units += 2;
    }
    int period = units + 60;    /* about 3.6 s pause between calls */
    int u = (int)fmod(t / dot, period);

    for (const char *p = text; *p; p++) {
        if (*p == ' ') { if (u < 4) return false; u -= 4; continue; }
        const char *m = morse_for(*p);
        if (!m) continue;
        for (const char *e = m; *e; e++) {
            int len = (*e == '-') ? 3 : 1;
            if (u < len) return true;
            u -= len;
            if (u < 1) return false;
            u -= 1;
        }
        if (u < 2) return false;
        u -= 2;
    }
    return false;
}

/* Mix a tone into out[]: amplitude a, starting phase ph, w radians per
 * sample. A rotating phasor instead of cexpf() per sample. */
static void add_tone(_Complex float *out, int n, float a, double ph, double w) {
    _Complex float z = a * cexpf(I * (float)fmod(ph, 2.0 * M_PI));
    _Complex float r = cexpf(I * (float)w);
    for (int i = 0; i < n; i++) {
        out[i] += z;
        z *= r;
    }
}

/* Generate one packet's worth of samples for one signal, mixed in. */
static void add_signal(sim_signal_t *s, double center, double rate, double t0, float noise_amp,
                       _Complex float *out, int n) {
    double off = s->freq - center;
    const double dt = 1.0 / rate;
    const double HALF_SPAN = rate * 0.48;  /* only generate what is on screen */

    switch (s->type) {
    case SIG_CARRIER:
    case SIG_CW: {
        if (fabs(off) > HALF_SPAN) return;
        if (s->type == SIG_CW && !cw_key_down(s->text, t0)) return;
        float a = noise_amp * powf(10.0f, s->level_db / 20.0f);
        double w = 2.0 * M_PI * off * dt;
        add_tone(out, n, a, s->phase, w);
        s->phase = fmod(s->phase + w * n, 2.0 * M_PI);
        break;
    }

    case SIG_FT8: {
        /* Six stations in the 200..2800 Hz audio window above the dial,
         * each sending 79 random 8-FSK symbols (160 ms, 6.25 Hz spacing)
         * from 0.5 s into every 15 s slot. Even/odd slots alternate. */
        if (fabs(off + 1500.0) > HALF_SPAN) return;
        double slot_t = fmod(t0, 15.0) - 0.5;
        if (slot_t < 0 || slot_t > 12.64) return;
        long slot_n = (long)(t0 / 15.0);
        int sym = (int)(slot_t / 0.160);
        for (int st = 0; st < 6; st++) {
            if (((slot_n + st) & 1) && st >= 3) continue;   /* lighter odd slots */
            uint32_t seed = s->seed * 7919u + (uint32_t)st * 104729u + (uint32_t)slot_n * 31u;
            double base = 300.0 + st * 410.0 + (seed % 97);
            uint32_t ss = seed ^ ((uint32_t)sym * 2654435761u);
            int tone = xorshift32(&ss) & 7;
            double f = off + base + tone * 6.25;
            float a = noise_amp * powf(10.0f, (s->level_db - st * 2.5f) / 20.0f);
            add_tone(out, n, a, fmod(t0 * 2.0 * M_PI * f, 2.0 * M_PI), 2.0 * M_PI * f * dt);
        }
        break;
    }

    case SIG_SSB: {
        /* A talker: a few voice-band harmonics with a syllable-rate
         * envelope, on for ~70 % of the time in overs of 20-40 s. */
        if (fabs(off) > HALF_SPAN) return;
        double over = fmod(t0 + s->seed * 11.0, 45.0);
        if (over > 32.0) return;
        double env = 0.5 + 0.5 * sin(t0 * 2.0 * M_PI * 3.1 + s->seed)
                         * sin(t0 * 2.0 * M_PI * 0.7 + s->seed * 2.0);
        if (env < 0.15) return;
        float a = noise_amp * powf(10.0f, s->level_db / 20.0f) * (float)env;
        double pitch = 120.0 + 25.0 * sin(t0 * 1.3 + s->seed);
        for (int h = 3; h <= 22; h += 2) {
            double f = off + pitch * h;
            float ah = a / (1.0f + 0.25f * h);
            add_tone(out, n, ah, fmod(t0 * 2.0 * M_PI * f, 2.0 * M_PI), 2.0 * M_PI * f * dt);
        }
        break;
    }

    case SIG_WWV: {
        /* AM: carrier plus 1 kHz tone sidebands, with the second tick. */
        if (fabs(off) > HALF_SPAN) return;
        float a = noise_amp * powf(10.0f, s->level_db / 20.0f);
        double frac = fmod(t0, 1.0);
        float m = (frac < 0.005) ? 0.9f : ((fmod(t0, 60.0) < 45.0) ? 0.5f : 0.0f);
        double w = 2.0 * M_PI * off * dt;
        double wm = 2.0 * M_PI * 1000.0 * dt;
        double pm = fmod(t0 * 2.0 * M_PI * 1000.0, 2.0 * M_PI);
        /* carrier * (1 + m cos) = carrier + two sidebands of m/2 */
        add_tone(out, n, a, s->phase, w);
        if (m > 0.0f) {
            add_tone(out, n, a * m * 0.5f, s->phase + pm, w + wm);
            add_tone(out, n, a * m * 0.5f, s->phase - pm, w - wm);
        }
        s->phase = fmod(s->phase + w * n, 2.0 * M_PI);
        break;
    }
    }
}

/* ------------------------------------------------------------------ */
/* Flow (stands in for the UART packets)                              */
/* ------------------------------------------------------------------ */

static struct timespec  next_packet;
static bool             flow_started = false;

/* ATU tuning sequence state. */
static double           atu_start = 0.0;

bool x6100_flow_init() {
    clock_gettime(CLOCK_MONOTONIC, &next_packet);
    flow_started = true;
    return true;
}

bool x6100_flow_restart() {
    clock_gettime(CLOCK_MONOTONIC, &next_packet);
    return true;
}

static void advance_deadline(void) {
    next_packet.tv_nsec += PACKET_MS * 1000000L;
    while (next_packet.tv_nsec >= 1000000000L) {
        next_packet.tv_nsec -= 1000000000L;
        next_packet.tv_sec++;
    }
}

static uint32_t current_freq(void) {
    x6100_vi_vm_t vm = { reg_get(x6100_vi_vm) };
    return reg_get(vm.v.vfo == X6100_VFO_A ? x6100_vfoa_freq : x6100_vfob_freq);
}

static x6100_mode_t current_mode(void) {
    x6100_vi_vm_t vm = { reg_get(x6100_vi_vm) };
    return (x6100_mode_t)reg_get(vm.v.vfo == X6100_VFO_A ? x6100_vfoa_mode : x6100_vfob_mode);
}

/* Simulated antenna: resonant mid-band on each ham band. */
static float sim_vswr(uint32_t f) {
    static const uint32_t centers[] = {
        1900000, 3700000, 5360000, 7120000, 10125000, 14150000, 18110000,
        21200000, 24940000, 28500000, 51000000
    };
    double best = 1e12;
    for (size_t i = 0; i < sizeof(centers) / sizeof(centers[0]); i++) {
        double d = fabs((double)f - centers[i]) / (centers[i] * 0.02);
        if (d < best) best = d;
    }
    float v = 1.1f + (float)(best * best) * 1.8f;
    return v > 9.9f ? 9.9f : v;
}

bool x6100_flow_read(x6100_flow_t *pack) {
    if (!flow_started) {
        usleep(PACKET_MS * 1000);
        return false;
    }

    /* Pace like the real BASE: one packet every 35 ms. */
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    if ((now.tv_sec - next_packet.tv_sec) * 1000000000L + (now.tv_nsec - next_packet.tv_nsec)
            > 500000000L) {
        next_packet = now;  /* fell far behind (debugger, suspend): resync */
    }
    clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next_packet, NULL);
    advance_deadline();

    memset(pack, 0, sizeof(*pack));
    pack->magic = 0xAA5555AA;

    uint32_t    trx = reg_get(x6100_sple_atue_trx);
    uint32_t    freq = current_freq();
    x6100_mode_t mode = current_mode();
    double      t0 = now_s();
    float       set_pwr = ((reg_get(x6100_rfg_txpwr) >> 8) & 0xFF) * 0.1f;

    bool cw_mode = (mode == x6100_mode_cw || mode == x6100_mode_cwr);
    bool tx = (trx & (x6100_iptt | x6100_modem_trx | x6100_swrscan_trx)) != 0
              || (cw_mode && morse_key_level == 0);
    float vswr = sim_vswr(freq);

    /* ATU: transmit a carrier for 1.5 s while the SWR comes down, then
     * report the match. The GUI clears the tune bit once it sees it. */
    if (trx & x6100_atu_tune) {
        if (atu_start == 0.0) atu_start = t0;
        double el = t0 - atu_start;
        if (el < 1.5) {
            /* From this antenna's SWR down to 1.1 as the tuner matches. */
            tx = true;
            vswr = 1.1f + (vswr + 0.5f - 1.1f) * (float)(1.0 - el / 1.5);
        } else {
            tx = false;
            pack->flag.atu_status = 1;
            pack->atu_params = 0x00A51234u;
        }
    } else {
        atu_start = 0.0;
    }

    pack->flag.tx = tx;
    pack->flag.vext = 1;
    pack->vext = 138;       /* 13.8 V */
    pack->vbat = 82;        /* 8.2 V */
    pack->batcap = 95;

    if (tx) {
        float p = (trx & x6100_swrscan_trx) ? 5.0f : set_pwr;
        pack->tx_power = (uint8_t)(p * 10.0f);
        pack->vswr = (uint8_t)(vswr * 10.0f);
        pack->alc_level = 100;  /* the GUI shows 10 - this / 10: no ALC action */
    }

    /* The frequency the samples are centred on, as the patched BASE
     * reports it (see radio_tick()): the VFO register already has the IF
     * shift taken off; RIT/XIT, and the CW tone or AM/FM offsets, aren't. */
    /* (While transmitting the same centre, with XIT for RIT, so the
     * display doesn't jump at every over; the TX signal sits where it
     * is on the air.) */
    uint32_t tone = (reg_get(x6100_ks_km_kimb_cwtone_cwvol_cwtrain) >> 12) & 0x7FF;
    int32_t  lo = (int32_t)freq + (int32_t)reg_get(tx ? x6100_xit : x6100_rit);
    int32_t  mode_ofs = 0;
    switch (mode) {
        case x6100_mode_cw:  mode_ofs = -(int32_t)tone; break;
        case x6100_mode_cwr: mode_ofs = (int32_t)tone; break;
        case x6100_mode_am:  mode_ofs = -100; break;
        case x6100_mode_nfm: mode_ofs = -200; break;
        default: break;
    }
    lo += mode_ofs;

    /* Zoom: the BASE decimates by 1, 2, 4 or 8. */
    uint8_t dec_log2 = (reg_get(x6100_rfg_txpwr) >> 16) & 0xF;
    if (dec_log2 > 3) dec_log2 = 3;
    double rate = FULL_RATE / (1 << dec_log2);

    x6100_reg_flow_fmt_fm_emp_t fmt = { reg_get(x6100_flow_fm_emp) };
    bool bf16 = fmt.v.flow_fp16;
    int  n = bf16 ? MAX_SAMPLES : 512;

    /* Samples: noise floor plus whatever is on this part of the band.
     * While transmitting the BASE sends the TX signal instead. */
    static _Complex float smp[MAX_SAMPLES];
    const float noise_amp = 0.00004f;      /* noise floor about S3-S4 on 20 m */

    if (tx) {
        for (int i = 0; i < n; i++) {
            smp[i] = noise_amp * 0.05f * (grand(&rng_state) + I * grand(&rng_state));
        }
        /* A carrier for CW, AM and FM; a 1.5 kHz tone for the digital
         * modes (the modem); nothing for voice with no microphone here. */
        double carrier = -mode_ofs;
        bool   on = true;
        switch (mode) {
            case x6100_mode_usb_dig: carrier = 1500.0; break;
            case x6100_mode_lsb_dig: carrier = -1500.0; break;
            case x6100_mode_usb:
            case x6100_mode_lsb:     on = false; break;
            default: break;
        }
        if (on) {
            add_tone(smp, n, noise_amp * 300.0f, 0.0, 2.0 * M_PI * carrier / rate);
        }
    } else {
        uint8_t band = band_index(freq);
        /* Low bands are noisier. */
        float floor = noise_amp * (band < 6 ? 1.6f : (band < 12 ? 1.0f : 0.7f));
        for (int i = 0; i < n; i++) {
            smp[i] = floor * (grand(&rng_state) + I * grand(&rng_state));
        }
        for (size_t k = 0; k < NUM_SIGNALS; k++) {
            add_signal(&signals[k], (double)lo, rate, t0, noise_amp, smp, n);
        }
    }

    /* The BASE sends I and Q the other way round (dsp.cpp swaps them). */
    if (bf16) {
        /* bf16: the top half of each float. */
        static uint16_t out[MAX_SAMPLES * 2];
        for (int i = 0; i < n; i++) {
            union { float f; uint32_t u; } re = { cimagf(smp[i]) }, im = { crealf(smp[i]) };
            out[2 * i]     = (uint16_t)(re.u >> 16);
            out[2 * i + 1] = (uint16_t)(im.u >> 16);
        }
        memcpy(pack->samples, out, sizeof(out));
    } else {
        for (int i = 0; i < n; i++) {
            pack->samples[i] = cimagf(smp[i]) + I * crealf(smp[i]);
        }
    }

    static int32_t prev_lo;
    pack->flow_info.lo_freq   = (uint32_t)lo;
    pack->flow_info.flow_fmt  = bf16 ? 1 : 0;
    pack->flow_info.fft_dec   = dec_log2;
    pack->flow_info.vary_freq = (lo != prev_lo);
    pack->flow_info.flow_seq_n = 0;
    pack->flow_info.flow_seq_total = 1;
    prev_lo = lo;

    pack->hkey = 0;
    return true;
}
