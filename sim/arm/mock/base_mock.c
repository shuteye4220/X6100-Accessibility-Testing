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
 *  frequency it is centred on, plus the power, TX and ATU flags. The bands
 *  have some simulated activity (FT8, CW, SSB, WWV) so the spectrum,
 *  waterfall and S-meter have something to show, and PTT, ATU tuning and
 *  SWR scans behave plausibly.
 *
 *  The digital traffic repeats every minute: FT8, FT4, FT2 and JS8
 *  stations working each other, an RTTY CQ (see the scripts below), and
 *  PSK31, Olivia and JTTY QSOs, WSPR and FST4W (every two minutes), a
 *  NAVTEX forecast, a DSC call, an SSTV picture, and a WeFax chart every
 *  two minutes (digi_traffic.h).
 *
 *  It also makes the receiver audio the BASE would send to the codec,
 *  demodulated from the same signals for the mode, filter and RF gain set:
 *  real FT8 messages (ft8_lib's encoder) the GUI's FT8 app decodes, Morse
 *  the CW decoder reads, talkers, WWV's tone and ticks, and band noise.
 */

#define _GNU_SOURCE

#include "aether_radio/x6100_control/low/control.h"
#include "aether_radio/x6100_control/low/flow.h"
#include "aether_radio/x6100_control/low/gpio.h"
#include "aether_radio/x6100_control/low/fw_upgrade.h"
#include "aether_radio/x6100_control/control.h"

#include "sim_base.h"
#include "base_audio.h"
#include "digi_traffic.h"
#include "js8_traffic.h"

#include <ft8lib/constants.h>
#include <ft8lib/encode.h>
#include <ft8lib/message.h>

#include <complex.h>
#include <math.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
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

    /* Before the radio thread starts: the BASE's audio has somewhere to go. */
    sim_audio_start();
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

/* The flow's UART (internal to the library; exported, so here too). */
bool x6100_uart_open_fd() {
    return true;
}

bool x6100_uart_close_fd() {
    return true;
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

typedef enum {
    SIG_FT8, SIG_FT4, SIG_FT2, SIG_JS8, SIG_RTTY, SIG_DIGI, SIG_CW, SIG_SSB, SIG_WWV, SIG_CARRIER
} sig_type_t;

/* The modes a band of several stations at audio offsets above the dial. */
#define IS_SLOTTED(t) ((t) == SIG_FT8 || (t) == SIG_FT4 || (t) == SIG_FT2 || (t) == SIG_JS8)
#define IS_DIGITAL(t) (IS_SLOTTED(t) || (t) == SIG_DIGI)

typedef struct {
    double      freq;       /* Hz, absolute (FT8, FT4, JS8: the dial; RTTY: centre) */
    sig_type_t  type;
    float       level_db;   /* relative to the noise floor */
    const char *text;       /* CW and RTTY message */
    uint32_t    seed;
    double      phase;      /* IQ carrier phase */

    /* Receiver audio state */
    double      aphase[32]; /* per tone: FT8 stations, voice harmonics */
    float       aenv;       /* CW keying envelope */

    /* FT8, FT4: each station's tones for the slot it last sent in */
    long        ft8_slot[6];
    uint8_t     ft8_tones[6][FT4_NN];
    bool        ft8_valid[6];

    /* RTTY: the message as mark (1) and space (0), per half bit */
    uint8_t    *rtty_bits;
    int         rtty_n;

    /* SIG_DIGI: its channel in digi_channels[] */
    int         digi;
} sim_signal_t;

static sim_signal_t signals[] = {
    /* 20 m */
    { 14074000, SIG_FT8, 22, NULL, 1 },
    { 14025500, SIG_CW, 30, "CQ CQ DE VE3SIM VE3SIM K", 2 },
    { 14031200, SIG_CW, 18, "TEST DE K1SIM K1SIM", 3 },
    { 14205000, SIG_SSB, 32, NULL, 4 },
    { 14250000, SIG_SSB, 24, NULL, 5 },
    { 14100000, SIG_CARRIER, 14, NULL, 6 },   /* NCDXF beacon slot */
    { 14080000, SIG_FT4, 20, NULL, 24 },
    { 14078000, SIG_JS8, 20, NULL, 25 },
    { 14087800, SIG_RTTY, 26, "RYRYRY CQ CQ CQ DE VE3SIM VE3SIM PSE K", 26 },
    { 14084000, SIG_FT2, 20, NULL, 31 },
    { .freq = 14070000, .type = SIG_DIGI, .level_db = 20, .seed = 32, .digi = DIGI_CH_PSK31 },
    { .freq = 14071000, .type = SIG_DIGI, .level_db = 20, .seed = 33, .digi = DIGI_CH_OLIVIA },
    { .freq = 14090000, .type = SIG_DIGI, .level_db = 20, .seed = 34, .digi = DIGI_CH_JTTY },
    { .freq = 14095600, .type = SIG_DIGI, .level_db = 20, .seed = 35, .digi = DIGI_CH_WSPR },
    /* 40 m */
    { 7074000, SIG_FT8, 26, NULL, 7 },
    { 7030000, SIG_CW, 28, "CQ CQ DE VA3SIM VA3SIM K", 8 },
    { 7047500, SIG_FT4, 22, NULL, 27 },
    { 7078000, SIG_JS8, 22, NULL, 28 },
    { 7043800, SIG_RTTY, 24, "CQ TEST DE K1SIM K1SIM TEST", 29 },
    { 7062000, SIG_FT2, 20, NULL, 36 },
    { .freq = 7040000, .type = SIG_DIGI, .level_db = 22, .seed = 37, .digi = DIGI_CH_PSK31 },
    { .freq = 7071000, .type = SIG_DIGI, .level_db = 22, .seed = 38, .digi = DIGI_CH_OLIVIA },
    { .freq = 7038600, .type = SIG_DIGI, .level_db = 20, .seed = 39, .digi = DIGI_CH_WSPR },
    { 7150000, SIG_SSB, 34, NULL, 9 },
    { 7188000, SIG_SSB, 22, NULL, 10 },
    /* 80 m */
    { 3573000, SIG_FT8, 24, NULL, 11 },
    { 3540000, SIG_CW, 26, "CQ DE W2SIM W2SIM K", 12 },
    { 3578000, SIG_JS8, 20, NULL, 30 },
    { 3750000, SIG_SSB, 30, NULL, 13 },
    /* 30, 17, 15, 12, 10 m FT8 */
    { 10136000, SIG_FT8, 20, NULL, 14 },
    { 18100000, SIG_FT8, 18, NULL, 15 },
    { 21074000, SIG_FT8, 18, NULL, 16 },
    { 24915000, SIG_FT8, 14, NULL, 17 },
    { 28074000, SIG_FT8, 16, NULL, 18 },
    { 21025000, SIG_CW, 20, "CQ CQ DE VE7SIM K", 19 },
    { 28400000, SIG_SSB, 20, NULL, 20 },
    { .freq = 21090000, .type = SIG_DIGI, .level_db = 18, .seed = 40, .digi = DIGI_CH_JTTY },
    /* SSTV: a Robot 36 picture every minute, on the calling frequencies (USB) */
    { .freq = 14230000, .type = SIG_DIGI, .level_db = 24, .seed = 46, .digi = DIGI_CH_SSTV },
    { .freq = 21340000, .type = SIG_DIGI, .level_db = 20, .seed = 47, .digi = DIGI_CH_SSTV },
    { .freq = 28680000, .type = SIG_DIGI, .level_db = 18, .seed = 48, .digi = DIGI_CH_SSTV },
    /* WeFax: a test chart every two minutes, from "NMF Boston" on 9110.0
     * and "DDK3 Hamburg" on 7880.0 kHz (dial 1.5 kHz below, USB, as the app) */
    { .freq = 9108500, .type = SIG_DIGI, .level_db = 26, .seed = 49, .digi = DIGI_CH_WEFAX },
    { .freq = 7878500, .type = SIG_DIGI, .level_db = 24, .seed = 50, .digi = DIGI_CH_WEFAX },
    { .freq = 10138700, .type = SIG_DIGI, .level_db = 18, .seed = 41, .digi = DIGI_CH_WSPR },
    /* NAVTEX (518 and 4209.5 kHz) and DSC (8414.5 and 2187.5 kHz): the
     * dial 1 kHz below, USB, as their apps tune */
    { .freq = 517000, .type = SIG_DIGI, .level_db = 26, .seed = 42, .digi = DIGI_CH_NAVTEX },
    { .freq = 4208500, .type = SIG_DIGI, .level_db = 22, .seed = 43, .digi = DIGI_CH_NAVTEX },
    { .freq = 8413500, .type = SIG_DIGI, .level_db = 24, .seed = 44, .digi = DIGI_CH_DSC },
    { .freq = 2186500, .type = SIG_DIGI, .level_db = 24, .seed = 45, .digi = DIGI_CH_DSC },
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

/* ---- FT8 ---------------------------------------------------------- */

/* Six stations per FT8 frequency, three in even slots and three in odd,
 * in three QSOs. Each sends two of its lines a minute (one each in its two
 * slots), so the band repeats every minute. */
static const char *ft8_script[6][2] = {
    /* even slots */
    { "CQ VE3SIM FN25",     "VE7SIM VE3SIM -12" },
    { "CQ K1SIM FN42",      "W2SIM K1SIM -15" },
    { "G4SIM VA3SIM RR73",  "CQ VA3SIM FN15" },
    /* odd slots */
    { "VE3SIM VE7SIM CN89", "VE3SIM VE7SIM R-07" },
    { "K1SIM W2SIM FN20",   "K1SIM W2SIM R-09" },
    { "VA3SIM G4SIM 73",    "VA3SIM G4SIM IO91" },
};

/* Four stations per FT4 frequency (7.5 s slots: eight a minute), two QSOs
 * from CQ to 73 each minute. FT2 (3.75 s slots) sends the same, twice a
 * minute. */
static const char *ft4_script[4][4] = {
    /* even slots */
    { "CQ VE3SIM FN25",    "K1SIM VE3SIM -05",  "K1SIM VE3SIM RR73", "CQ VE3SIM FN25" },
    { "CQ W2SIM FN20",     "CQ W2SIM FN20",     "G4SIM W2SIM -11",   "G4SIM W2SIM RR73" },
    /* odd slots */
    { "VE3SIM K1SIM FN42", "VE3SIM K1SIM R-08", "VE3SIM K1SIM 73",   "CQ K1SIM FN42" },
    { "CQ G4SIM IO91",     "W2SIM G4SIM IO91",  "W2SIM G4SIM R-06",  "CQ G4SIM IO91" },
};

/* The three slotted modes: slot length, start into the slot (as WSJT-X
 * and JS8Call send), symbol length, tone spacing, symbols. */
typedef struct {
    double slot_s, start_s, symbol_s, spacing_hz;
    int    nn;
    int    stations; /* FT8, FT4: stations per frequency */
} dig_mode_t;

static const dig_mode_t dig_ft8 = { FT8_SLOT_TIME, 0.5, FT8_SYMBOL_PERIOD, 6.25, FT8_NN, 6 };
static const dig_mode_t dig_ft4 = { FT4_SLOT_TIME, 0.5, FT4_SYMBOL_PERIOD, 1.0 / FT4_SYMBOL_PERIOD, FT4_NN, 4 };
static const dig_mode_t dig_ft2 = { 3.75, 0.5, 0.024, 1.0 / 0.024, FT4_NN, 4 }; /* FT4 at twice the speed */
static const dig_mode_t dig_js8 = { 15.0, 0.5, 0.160, 6.25, JS8_NN, 0 };

static const dig_mode_t *dig_mode(const sim_signal_t *s) {
    switch (s->type) {
    case SIG_FT4: return &dig_ft4;
    case SIG_FT2: return &dig_ft2;
    case SIG_JS8: return &dig_js8;
    default:      return &dig_ft8;
    }
}

/* Audio offset above the dial of FT8/FT4 station st on this frequency. */
static double ft8_offset(const sim_signal_t *s, int st) {
    double step = s->type == SIG_FT4 ? 450.0 : (s->type == SIG_FT2 ? 300.0 : 410.0);
    return 300.0 + st * step + (s->seed * 37u + st * 13u) % 97u;
}

static float ft8_level(const sim_signal_t *s, int st) {
    return s->level_db - st * 2.5f;
}

/* The tones FT8/FT4 station st sends in slot slot_n, or NULL if it is
 * listening (the first half of the stations in even slots, the rest odd). */
static const uint8_t *ft8_tones(sim_signal_t *s, int st, long slot_n) {
    const bool ft4  = s->type == SIG_FT4 || s->type == SIG_FT2; /* FT2: FT4's tones */
    const int  half = dig_mode(s)->stations / 2;

    if ((slot_n & 1) != (st >= half)) return NULL;
    if (s->ft8_valid[st] && s->ft8_slot[st] == slot_n) return s->ft8_tones[st];

    ftx_message_t msg;
    const char   *text = ft4 ? ft4_script[st][(slot_n / 2) % 4] : ft8_script[st][(slot_n / 2) % 2];
    if (ftx_message_encode(&msg, NULL, text) != FTX_MESSAGE_RC_OK) {
        return NULL;
    }
    if (ft4) {
        ft4_encode(msg.payload, s->ft8_tones[st]);
    } else {
        ft8_encode(msg.payload, s->ft8_tones[st]);
    }
    s->ft8_slot[st] = slot_n;
    s->ft8_valid[st] = true;
    return s->ft8_tones[st];
}

/* One tone of one station on the air. */
typedef struct {
    double f;        /* Hz above the dial (the signal's freq) */
    float  level_db; /* above the noise, as level_db */
    int    ph;       /* its receiver audio phase: aphase[ph] */
} dig_tone_t;

#define DIG_MAX 8

/* The stations sending on a digital frequency at time t (UTC seconds):
 * each one's tone now. */
static int dig_tones_at(sim_signal_t *s, double t, dig_tone_t *out) {
    const dig_mode_t *m      = dig_mode(s);
    long              slot_n = (long)floor(t / m->slot_s);
    double            in     = t - slot_n * m->slot_s - m->start_s;

    if (in < 0.0) return 0;
    int sym = (int)(in / m->symbol_s);
    if (sym >= m->nn) return 0;

    int n = 0;
    if (s->type == SIG_JS8) {
        /* The minute's traffic (js8_traffic.h), one slot of it. */
        int slot = (int)(slot_n % JS8_TRAFFIC_SLOTS);
        for (size_t k = 0; k < JS8_NUM_FRAMES && n < DIG_MAX; k++) {
            const js8_frame_t *fr = &js8_frames[k];
            if (fr->slot != slot) continue;
            out[n].f        = fr->offset_hz + fr->tones[sym] * m->spacing_hz;
            out[n].level_db = s->level_db + (float)fr->level_db - 20.0f;
            out[n].ph       = 8 + (int)k % 24;
            n++;
        }
        return n;
    }
    for (int st = 0; st < m->stations && n < DIG_MAX; st++) {
        const uint8_t *tones = ft8_tones(s, st, slot_n);
        if (!tones) continue;
        out[n].f        = ft8_offset(s, st) + tones[sym] * m->spacing_hz;
        out[n].level_db = ft8_level(s, st);
        out[n].ph       = st;
        n++;
    }
    return n;
}

/* ---- RTTY ---------------------------------------------------------- */

/* 45.45 baud, 170 Hz shift, Baudot (ITA2): mark is the higher frequency.
 * The message goes out once a minute, from 5 s past, with a second of
 * mark before it. */
#define RTTY_BAUD   45.45
#define RTTY_SHIFT  170.0
#define RTTY_START  5.0

static const char rtty_letters[32] = "\0E\nA SIU\rDRJNFCKTZLWHYPQOBG\0MXV\0";
static const char rtty_figures[32] = "\0" "3\n- \a87\r$4',!:(5\")2#6019?&\0./;\0";
#define RTTY_LTRS 31
#define RTTY_FIGS 27

static void rtty_put_char(uint8_t *bits, int *n, int code) {
    bits[(*n)++] = 0; /* start: a bit of space */
    bits[(*n)++] = 0;
    for (int b = 0; b < 5; b++) {
        uint8_t v = (code >> b) & 1;
        bits[(*n)++] = v;
        bits[(*n)++] = v;
    }
    for (int h = 0; h < 3; h++) bits[(*n)++] = 1; /* 1.5 stop bits of mark */
}

static int rtty_code(char c, bool *figs) {
    for (int i = 0; i < 32; i++) {
        if (i == RTTY_LTRS || i == RTTY_FIGS || i == 0) continue;
        if (rtty_letters[i] == c) return (*figs && c != ' ' && c != '\n' && c != '\r') ? -(i + 1) : i;
        if (rtty_figures[i] == c) return *figs ? i : -(i + 1 + 32);
    }
    return -100;
}

/* The message as half bits, built once. */
static void rtty_build(sim_signal_t *s) {
    size_t   len  = strlen(s->text);
    /* Each character 15 half bits, with a shift before it at most. */
    int      max  = (int)(len * 2 + 4) * 15 + 120;
    uint8_t *bits = malloc((size_t)max);
    int      n    = 0;
    bool     figs = false;

    if (!bits) return;
    for (int i = 0; i < 90; i++) bits[n++] = 1; /* about a second of mark */
    rtty_put_char(bits, &n, RTTY_LTRS);
    for (size_t i = 0; i < len; i++) {
        int code = rtty_code(s->text[i], &figs);
        if (code == -100) continue;
        if (code < -32) { /* a figure while in letters */
            rtty_put_char(bits, &n, RTTY_FIGS);
            figs = true;
            code = -code - 1 - 32;
        } else if (code < 0) { /* a letter while in figures */
            rtty_put_char(bits, &n, RTTY_LTRS);
            figs = false;
            code = -code - 1;
        }
        rtty_put_char(bits, &n, code);
    }
    rtty_put_char(bits, &n, 8); /* CR LF */
    rtty_put_char(bits, &n, 2);
    for (int i = 0; i < 20; i++) bits[n++] = 1;
    s->rtty_bits = bits;
    s->rtty_n    = n;
}

/* The RTTY station's frequency now, above its centre (+85 mark, -85
 * space), or false while it isn't sending. */
static bool rtty_shift_at(sim_signal_t *s, double t, double *shift) {
    if (!s->rtty_bits) rtty_build(s);
    if (!s->rtty_bits) return false;
    double in = fmod(t, 60.0) - RTTY_START;
    if (in < 0.0) return false;
    long h = (long)(in * RTTY_BAUD * 2.0);
    if (h >= s->rtty_n) return false;
    *shift = s->rtty_bits[h] ? RTTY_SHIFT / 2.0 : -RTTY_SHIFT / 2.0;
    return true;
}

/* ---- Voice --------------------------------------------------------- */

#define VOICE_MAX 32

/* A talker's spectrum at time t: harmonics of a wandering pitch shaped by
 * two formants that change every syllable, in overs of about 30 s with
 * pauses. Frequencies are above the carrier (below it on LSB, see
 * voice_side()). Returns the number of parts; the amplitudes include the
 * syllable envelope, and add up to about 1 at most. */
static int voice_parts(const sim_signal_t *s, double t, float *f, float *a) {
    double over = fmod(t + s->seed * 11.0, 45.0);
    if (over > 32.0) return 0;

    double syl_t = t * 4.2 + s->seed;
    long   syl = (long)floor(syl_t);
    double ph = syl_t - syl;
    uint32_t r = ((uint32_t)syl * 2654435761u) ^ (s->seed * 40503u) ^ 0x9E3779B9u;
    if (!r) r = 1;
    float u1 = urand(&r), u2 = urand(&r), u3 = urand(&r);
    if (u3 < 0.18f) return 0;   /* a gap between words */

    float  env = powf(sinf((float)(M_PI * ph)), 0.6f);
    float  f1 = 300.0f + 500.0f * u1;
    float  f2 = 900.0f + 1300.0f * u2;
    double pitch = 115.0 + 18.0 * sin(t * 1.3 + s->seed) + 9.0 * sin(t * 6.1 + s->seed * 3.0);

    int n = 0;
    for (int k = 2; n < VOICE_MAX; k++) {
        float fk = (float)(pitch * k);
        if (fk > 2900.0f) break;
        float d1 = (fk - f1) / 160.0f, d2 = (fk - f2) / 260.0f;
        float g = expf(-d1 * d1) + 0.6f * expf(-d2 * d2) + 0.04f;
        f[n] = fk;
        a[n] = env * g * 0.3f;
        n++;
    }
    return n;
}

/* Stations below 10 MHz talk on LSB, as on the air. */
static int voice_side(const sim_signal_t *s) {
    return s->freq < 10000000.0 ? -1 : +1;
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

    case SIG_DIGI: {
        if (fabs(off + 1500.0) > HALF_SPAN) return;
        const digi_channel_t *ch = &digi_channels[s->digi];
        double                tc = fmod(t0, ch->cycle_s);
        for (int k = 0; k < ch->count; k++) {
            double f;
            float  sa;
            const digi_tx_t *x = &digi_txs[ch->first + k];
            if (!digi_eval(x, tc, &f, &sa)) continue;
            f += off;
            float a = noise_amp * powf(10.0f, (s->level_db + x->level_db - 20.0f) / 20.0f) * sa;
            add_tone(out, n, a, fmod(t0 * 2.0 * M_PI * f, 2.0 * M_PI), 2.0 * M_PI * f * dt);
        }
        break;
    }

    case SIG_FT8:
    case SIG_FT4:
    case SIG_FT2:
    case SIG_JS8: {
        /* The stations' real signals (8-FSK, FT4 4-FSK), at their audio
         * offsets above the dial, in their slots. */
        if (fabs(off + 1500.0) > HALF_SPAN) return;
        dig_tone_t d[DIG_MAX];
        int        nd = dig_tones_at(s, t0, d);
        for (int k = 0; k < nd; k++) {
            double f = off + d[k].f;
            float  a = noise_amp * powf(10.0f, d[k].level_db / 20.0f);
            add_tone(out, n, a, fmod(t0 * 2.0 * M_PI * f, 2.0 * M_PI), 2.0 * M_PI * f * dt);
        }
        break;
    }

    case SIG_RTTY: {
        if (fabs(off) > HALF_SPAN) return;
        double sh;
        if (!rtty_shift_at(s, t0, &sh)) return;
        double f = off + sh;
        float  a = noise_amp * powf(10.0f, s->level_db / 20.0f);
        add_tone(out, n, a, fmod(t0 * 2.0 * M_PI * f, 2.0 * M_PI), 2.0 * M_PI * f * dt);
        break;
    }

    case SIG_SSB: {
        if (fabs(off) > HALF_SPAN) return;
        float vf[VOICE_MAX], va[VOICE_MAX];
        int   nv = voice_parts(s, t0, vf, va);
        float a = noise_amp * powf(10.0f, s->level_db / 20.0f) * 2.0f;
        int   side = voice_side(s);
        for (int k = 0; k < nv; k++) {
            double f = off + side * vf[k];
            add_tone(out, n, a * va[k], fmod(t0 * 2.0 * M_PI * f, 2.0 * M_PI), 2.0 * M_PI * f * dt);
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
/* Receiver audio                                                     */
/* ------------------------------------------------------------------ */

#define AUDIO_N     (X6100_SIM_AUDIO_RATE * PACKET_MS / 1000)   /* 1680 a packet */
#define AUDIO_DT    (1.0 / X6100_SIM_AUDIO_RATE)

static _Atomic(x6100_sim_audio_cb_t) audio_cb;
static void                         *audio_user;

void x6100_sim_audio_subscribe(x6100_sim_audio_cb_t cb, void *user) {
    audio_user = user;
    atomic_store(&audio_cb, cb);
}

/* RBJ biquad, transposed direct form II. */
typedef struct {
    float b0, b1, b2, a1, a2;
    float z1, z2;
} biquad_t;

static void biquad_design(biquad_t *f, bool highpass, double fc) {
    double w0 = 2.0 * M_PI * fc / X6100_SIM_AUDIO_RATE;
    double c = cos(w0), al = sin(w0) / (2.0 * 0.7071);
    double a0 = 1.0 + al;
    double b0 = highpass ? (1.0 + c) / 2.0 : (1.0 - c) / 2.0;
    double b1 = highpass ? -(1.0 + c) : (1.0 - c);
    f->b0 = (float)(b0 / a0);
    f->b1 = (float)(b1 / a0);
    f->b2 = (float)(b0 / a0);
    f->a1 = (float)(-2.0 * c / a0);
    f->a2 = (float)((1.0 - al) / a0);
}

static inline float biquad_run(biquad_t *f, float x) {
    float y = f->b0 * x + f->z1;
    f->z1 = f->b1 * x - f->a1 * y + f->z2;
    f->z2 = f->b2 * x - f->a2 * y;
    return y;
}

/* The receive filter: two high-pass and two low-pass sections (24 dB per
 * octave each side) at the filter edges the GUI sets. */
static biquad_t rx_hp[2], rx_lp[2];
static int      rx_lo_hz = -1, rx_hi_hz = -1;

static void rx_filter_set(int lo, int hi) {
    if (lo == rx_lo_hz && hi == rx_hi_hz) return;
    rx_lo_hz = lo;
    rx_hi_hz = hi;
    for (int i = 0; i < 2; i++) {
        biquad_design(&rx_hp[i], true, lo);
        biquad_design(&rx_lp[i], false, hi);
    }
}

static double audio_clock;          /* UTC seconds of the next sample */
static float  agc_gain = 1.0f;
static int    agc_hang;             /* packets left to hold the gain */
static float  side_env;             /* CW sidetone keying envelope */
static double side_phase;

/* Audio frequency a signal at RF frequency f is heard at, for the mode,
 * or a negative number if it falls on the side the mode rejects. */
static double demod_freq(double f, uint32_t dial, x6100_mode_t mode, uint32_t tone) {
    double d = f - (double)dial;
    switch (mode) {
        case x6100_mode_lsb:
        case x6100_mode_lsb_dig: return -d;
        case x6100_mode_cw:      return d + tone;
        case x6100_mode_cwr:     return -d + tone;
        default:                 return d;      /* USB and the rest */
    }
}

static inline void add_sine(float *out, int i, float a, double *phase, double f) {
    out[i] += a * sinf((float)*phase);
    *phase += 2.0 * M_PI * f * AUDIO_DT;
    if (*phase > 2.0 * M_PI) *phase -= 2.0 * M_PI;
}

/* One packet of audio, from the signals near the dial. */
static void rx_audio(bool tx, uint32_t dial, x6100_mode_t mode, uint32_t tone, double t0) {
    x6100_sim_audio_cb_t cb = atomic_load(&audio_cb);
    if (!cb) return;

    static float   raw[AUDIO_N];
    static int16_t rx16[AUDIO_N], spk16[AUDIO_N];

    /* Keep the audio clock running sample by sample, in step with UTC
     * (FT8 needs that); start again if it drifts. */
    if (fabs(audio_clock - t0) > 0.2) audio_clock = t0;
    double ta = audio_clock;
    audio_clock += AUDIO_N * AUDIO_DT;

    uint32_t vol = reg_get(x6100_rxvol);
    float    vol_gain = vol ? powf(10.0f, ((float)vol - 55.0f) * 0.75f / 20.0f) : 0.0f;

    memset(raw, 0, sizeof(raw));

    if (tx) {
        /* Transmitting: the receiver is muted; CW gives a sidetone. */
        uint32_t cwreg = reg_get(x6100_ks_km_kimb_cwtone_cwvol_cwtrain);
        float    side_vol = ((cwreg >> 23) & 0x3F) / 40.0f;
        bool     key = (mode == x6100_mode_cw || mode == x6100_mode_cwr) && morse_key_level == 0;
        for (int i = 0; i < AUDIO_N; i++) {
            side_env += ((key ? 1.0f : 0.0f) - side_env) * 0.005f;
            if (side_env > 0.001f) add_sine(raw, i, 0.25f * side_env * side_vol, &side_phase, tone);
        }
        for (int i = 0; i < AUDIO_N; i++) {
            rx16[i] = 0;
            float v = raw[i] * vol_gain * 4.0f;
            spk16[i] = (int16_t)(32767.0f * (v > 1.0f ? 1.0f : (v < -1.0f ? -1.0f : v)));
        }
        cb(rx16, spk16, AUDIO_N, audio_user);
        return;
    }
    side_env = 0.0f;

    /* The receive filter. AM and FM: the GUI sends -high as the low edge. */
    int32_t lo = (int32_t)reg_get(x6100_filter1_low);
    int32_t hi = (int32_t)reg_get(x6100_filter1_high);
    bool    am = (mode == x6100_mode_am), fm = (mode == x6100_mode_nfm);
    if (am || fm) {
        lo = 80;
        hi = hi < 0 ? -hi : hi;
    }
    if (lo < 30) lo = 30;
    if (hi > 6000) hi = 6000;
    if (hi < lo + 100) hi = lo + 100;
    rx_filter_set(lo, hi);

    /* RF gain (0-100) before everything. */
    float rf = (reg_get(x6100_rfg_txpwr) & 0xFF) / 100.0f;

    uint8_t band = band_index(dial);
    float   noise = 0.05f * (band < 6 ? 1.6f : (band < 12 ? 1.0f : 0.7f));

    for (int i = 0; i < AUDIO_N; i++) {
        raw[i] = noise * grand(&rng_state);
    }

    for (size_t k = 0; k < NUM_SIGNALS; k++) {
        sim_signal_t *s = &signals[k];
        double        off = s->freq - (double)dial;
        float         amp = 0.05f * powf(10.0f, s->level_db / 20.0f);

        if (fabs(off) > (IS_DIGITAL(s->type) ? 9000.0 : 6000.0)) continue;

        switch (s->type) {
        case SIG_CARRIER:
        case SIG_CW: {
            if (am || fm) break;
            double af = demod_freq(s->freq, dial, mode, tone);
            if (af <= 0.0 || af > 8000.0) break;
            for (int i = 0; i < AUDIO_N; i++) {
                if (s->type == SIG_CW && (i % 48) == 0) {
                    /* the key, every ms, with 5 ms edges against clicks */
                    bool down = cw_key_down(s->text, ta + i * AUDIO_DT);
                    for (int j = 0; j < 48 && i + j < AUDIO_N; j++) {
                        s->aenv += ((down ? 1.0f : 0.0f) - s->aenv) * 0.004f;
                        add_sine(raw, i + j, amp * s->aenv, &s->aphase[0], af);
                    }
                }
                if (s->type == SIG_CARRIER) add_sine(raw, i, amp, &s->aphase[0], af);
            }
            break;
        }

        case SIG_DIGI: {
            if (am || fm) break;
            /* Looked up each quarter millisecond (NAVTEX and DSC send 100
             * Bd; PSK31's envelope through a reversal is a cosine). */
            const digi_channel_t *ch = &digi_channels[s->digi];
            for (int k = 0; k < ch->count; k++) {
                const digi_tx_t *x    = &digi_txs[ch->first + k];
                double           af   = -1.0;
                float            a    = 0.0f;
                float            base = 0.05f * powf(10.0f, (s->level_db + x->level_db - 20.0f) / 20.0f);
                double          *ph   = &s->aphase[8 + (ch->first + k) % 24];
                for (int i = 0; i < AUDIO_N; i++) {
                    if (i % 12 == 0) {
                        double f;
                        double tc = fmod(ta + i * AUDIO_DT, ch->cycle_s);
                        af = digi_eval(x, tc, &f, &a) ? demod_freq(s->freq + f, dial, mode, tone) : -1.0;
                    }
                    if (af > 0.0 && af < 8000.0) add_sine(raw, i, base * a, ph, af);
                }
            }
            break;
        }

        case SIG_FT8:
        case SIG_FT4:
        case SIG_FT2:
        case SIG_JS8: {
            if (am || fm) break;
            /* The tones looked up each millisecond (FT4's symbols are 48 ms):
             * this runs on the emulated CPU. */
            dig_tone_t d[DIG_MAX];
            double     af[DIG_MAX];
            float      a[DIG_MAX];
            int        nd = 0;
            for (int i = 0; i < AUDIO_N; i++) {
                if (i % 48 == 0) {
                    nd = dig_tones_at(s, ta + i * AUDIO_DT, d);
                    for (int k = 0; k < nd; k++) {
                        af[k] = demod_freq(s->freq + d[k].f, dial, mode, tone);
                        a[k]  = 0.05f * powf(10.0f, d[k].level_db / 20.0f);
                    }
                }
                for (int k = 0; k < nd; k++) {
                    if (af[k] <= 0.0 || af[k] > 8000.0) continue;
                    add_sine(raw, i, a[k], &s->aphase[d[k].ph], af[k]);
                }
            }
            break;
        }

        case SIG_RTTY: {
            if (am || fm) break;
            /* Looked up each half millisecond (a half bit is 11 ms). */
            double af = -1.0;
            for (int i = 0; i < AUDIO_N; i++) {
                if (i % 24 == 0) {
                    double sh;
                    af = rtty_shift_at(s, ta + i * AUDIO_DT, &sh) ? demod_freq(s->freq + sh, dial, mode, tone) : -1.0;
                }
                if (af > 0.0 && af < 8000.0) add_sine(raw, i, amp, &s->aphase[0], af);
            }
            break;
        }

        case SIG_SSB: {
            if (fm) break;
            float vf[VOICE_MAX], va[VOICE_MAX];
            int   nv = voice_parts(s, ta, vf, va);
            int   side = voice_side(s);
            for (int p = 0; p < nv; p++) {
                double rf_f = s->freq + side * vf[p];
                /* AM: an SSB voice comes through as a garble of its parts */
                double af = am ? fabs(rf_f - (double)dial) : demod_freq(rf_f, dial, mode, tone);
                if (af <= 0.0 || af > 8000.0) continue;
                for (int i = 0; i < AUDIO_N; i++) {
                    add_sine(raw, i, amp * va[p], &s->aphase[p], af);
                }
            }
            break;
        }

        case SIG_WWV: {
            if (fm) break;
            for (int i = 0; i < AUDIO_N; i++) {
                double t = ta + i * AUDIO_DT;
                double frac = fmod(t, 1.0);
                bool   tick = frac < 0.005;    /* the seconds tick */
                float  m = tick ? 0.9f : ((fmod(t, 60.0) < 45.0) ? 0.5f : 0.0f);
                if (am) {
                    /* the envelope: the tone and the ticks */
                    if (m > 0.0f) add_sine(raw, i, amp * m, &s->aphase[0], 1000.0);
                } else {
                    double af = demod_freq(s->freq, dial, mode, tone);
                    if (af > 0.0 && af < 8000.0) add_sine(raw, i, amp, &s->aphase[0], af);
                    double up = demod_freq(s->freq + 1000.0, dial, mode, tone);
                    double dn = demod_freq(s->freq - 1000.0, dial, mode, tone);
                    if (m > 0.0f && up > 0.0 && up < 8000.0) add_sine(raw, i, amp * m * 0.5f, &s->aphase[1], up);
                    if (m > 0.0f && dn > 0.0 && dn < 8000.0) add_sine(raw, i, amp * m * 0.5f, &s->aphase[2], dn);
                }
            }
            break;
        }
        }
    }

    /* Filter, then AGC: fast attack, about a second to recover, so weak
     * and strong signals come out at a comfortable level, as on the radio. */
    float peak = 1e-6f;
    for (int i = 0; i < AUDIO_N; i++) {
        float x = raw[i] * rf;
        for (int j = 0; j < 2; j++) {
            x = biquad_run(&rx_hp[j], x);
            x = biquad_run(&rx_lp[j], x);
        }
        raw[i] = x;
        float ax = fabsf(x);
        if (ax > peak) peak = ax;
    }
    float want = 0.35f / peak;
    if (want > 4.0f) want = 4.0f;      /* don't pump the noise up */
    if (want < agc_gain) {
        agc_gain = want;
        agc_hang = 30;                  /* hold about a second */
    } else if (agc_hang > 0) {
        agc_hang--;
    } else {
        agc_gain += (want - agc_gain) * 0.03f;
    }

    for (int i = 0; i < AUDIO_N; i++) {
        float y = tanhf(raw[i] * agc_gain);
        rx16[i]  = (int16_t)(y * 32000.0f);
        spk16[i] = (int16_t)(y * vol_gain * 32000.0f);
    }
    cb(rx16, spk16, AUDIO_N, audio_user);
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

    rx_audio(tx, freq, mode, tone, t0);
    return true;
}
