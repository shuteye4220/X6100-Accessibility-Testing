/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI
 *
 *  Winlink window. See dialog_winlink.h.
 *
 *  Start runs two programs, stopped again by Stop or closing the window:
 *  - The modem, one of four (the Modem key): xara (VARA HF), Mercury,
 *    ardopcf (ARDOP) or Data2G. It hears the receiver on the capture device the DSP
 *    reads and transmits into the codec output. xara keys the radio
 *    itself through winlink_rig.c (rigctld on 127.0.0.1:4532); for the
 *    others Pat does, through the same, when the modem asks.
 *    The modem listens on the radio only, on its usual ports plus 10;
 *    its usual ports are winlink_tap.c's, which passes everything on and
 *    copies the command lines here: connections, speed and busy are
 *    shown and spoken from them. The modem's own output is read for why
 *    it stopped, if it does.
 *  - Pat (/usr/bin/pat), the Winlink client, with its web page on port
 *    8080. Its settings come from the environment (PAT_*), so its own
 *    file - with the Winlink password set on its web page - is never
 *    rewritten here. Its files are in /mnt/winlink on the card.
 *
 *  Network access, off whenever the window opens: off, both listen on the
 *  radio only (127.0.0.1); on, on every network - so a phone or computer
 *  on the Wi-Fi can open Pat's web page or use the modem, and so can
 *  anyone else on that network. The rig control is never on the network.
 *
 *  While open: USB-D, a filter for the bandwidth, power at most 5 W as
 *  for FT8, mode locked; what was there before comes back on closing.
 *  Pat may change the frequency (to call a gateway) and back.
 */

#include "dialog_winlink.h"

#include "buttons.h"
#include "dialog.h"
#include "events.h"
#include "keyboard.h"
#include "lock_manager.h"
#include "main_screen.h"
#include "msg.h"
#include "radio.h"
#include "styles.h"
#include "voice.h"
#include "voice_text.h"
#include "winlink_rig.h"
#include "winlink_tap.h"
#include "cfg/cfg_api.h"
#include "lvgl/lvgl.h"

#include <aether_radio/x6100_control/control.h>

#include <arpa/inet.h>
#include <ctype.h>
#include <math.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <signal.h>
#include <sys/resource.h>
#include <spawn.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char **environ;

#define PAT_BIN     "/usr/bin/pat"
#define DATA_DIR    "/mnt/winlink"
#define PAT_OUT     DATA_DIR "/pat-output.txt" /* Pat's screen output, this run */
#define MERCURY_INI DATA_DIR "/mercury.ini"    /* written at each start */
#define CAPTURE_DEV "alsa_input.platform-sound.stereo-fallback"
#define PLAYBACK_DEV "alsa_output.platform-sound.stereo-fallback"
#define MODEM_OFFSET 10 /* the modem's own ports: its usual ones plus this */
#define PAT_PORT    8080
#define MAX_PWR     5.0f

#define LOG_LINES   6
#define LINE_LEN    96

typedef enum {
    LINK_IDLE,
    LINK_CALLING,
    LINK_CONNECTED,
} link_state_t;

typedef enum {
    MODEM_VARA,    /* xara */
    MODEM_MERCURY,
    MODEM_ARDOP,   /* ardopcf */
    MODEM_DATA2G,
    MODEM_COUNT,
} modem_id_t;

typedef struct {
    const char *name;      /* shown and spoken */
    const char *bin;
    bool        ardop;     /* ARDOP's host protocol and Pat transport, not VARA's */
    int         port;      /* the usual command port; data on the next */
    int         bw_hz[3];  /* the Bandwidth key's three */
    int         filter_low[3], filter_high[3]; /* around the 1500 Hz centre */
} modem_t;

static const modem_t modems[MODEM_COUNT] = {
    [MODEM_VARA]    = {"VARA", "/usr/bin/xara", false, 8300, {500, 2300, 2750}, {1000, 200, 50}, {2000, 2800, 2950}},
    [MODEM_MERCURY] = {"Mercury", "/usr/bin/mercury", false, 8300, {500, 2300, 2750}, {1000, 200, 50}, {2000, 2800, 2950}},
    [MODEM_ARDOP]   = {"ARDOP", "/usr/bin/ardopcf", true, 8515, {500, 1000, 2000}, {1000, 900, 400}, {2000, 2100, 2600}},
    /* 500 or 2300 Hz: it takes VARA's 2750 as 2300 */
    [MODEM_DATA2G]  = {"Data2G", "/usr/bin/data2g-host", false, 8300, {500, 2300, 2300}, {1000, 200, 200}, {2000, 2800, 2800}},
};

static const modem_t *cur_modem(void) {
    int m = param_i_get(cfg.winlink.modem());

    return &modems[m >= 0 && m < MODEM_COUNT ? m : MODEM_VARA];
}

static int bw_now(void) {
    int b = param_i_get(cfg.winlink.bw());

    return cur_modem()->bw_hz[b >= 0 && b < 3 ? b : 1];
}

static void construct_cb(lv_obj_t *parent);
static void destruct_cb();
static void key_cb(lv_event_t *e);

static void start_stop_cb(button_data_t *btn);
static void bw_cb(button_data_t *btn);
static void network_cb(button_data_t *btn);
static void status_cb(button_data_t *btn);
static void drive_cb(button_data_t *btn);
static void registered_cb(button_data_t *btn);
static void modem_cb(button_data_t *btn);

static const char *start_label(void);
static const char *bw_label(void);
static const char *network_label(void);
static const char *drive_label(void);
static const char *registered_label(void);
static const char *modem_label(void);

static buttons_page_t page_1;
static buttons_page_t page_2;

static button_data_t btn_p1 = {.type = BTN_TEXT, .label = "(WL 1:2)", .press = button_next_page_cb, .next = &page_2, .voice = "Winlink page 1"};
static button_data_t btn_start = {.type = BTN_TEXT_FN, .label_fn = start_label, .press = start_stop_cb};
static button_data_t btn_bw = {.type = BTN_TEXT_FN, .label_fn = bw_label, .press = bw_cb};
static button_data_t btn_network = {.type = BTN_TEXT_FN, .label_fn = network_label, .press = network_cb};
static button_data_t btn_status = {.type = BTN_TEXT, .label = "Status", .press = status_cb};

static button_data_t btn_p2 = {.type = BTN_TEXT, .label = "(WL 2:2)", .press = button_next_page_cb, .next = &page_1, .voice = "Winlink page 2"};
static button_data_t btn_drive = {.type = BTN_TEXT_FN, .label_fn = drive_label, .press = drive_cb};
static button_data_t btn_registered = {.type = BTN_TEXT_FN, .label_fn = registered_label, .press = registered_cb};
static button_data_t btn_modem = {.type = BTN_TEXT_FN, .label_fn = modem_label, .press = modem_cb};

static buttons_page_t page_1 = {
    {&btn_p1, &btn_start, &btn_bw, &btn_network, &btn_status}
};
static buttons_page_t page_2 = {
    {&btn_p2, &btn_drive, &btn_registered, &btn_modem}
};

static dialog_t dialog = {
    .run          = false,
    .construct_cb = construct_cb,
    .destruct_cb  = destruct_cb,
    .btn_page     = &page_1,
    .key_cb       = key_cb,
};

dialog_t *dialog_winlink = &dialog;

static struct {
    bool         running;
    bool         network;          /* off whenever the window opens */
    pid_t        modem;
    pid_t        pat;
    int          modem_out;        /* the modem's stdout and stderr, non-blocking */
    const modem_t *m;              /* the one running */
    char         partial[256];     /* an unfinished line from it */
    size_t       partial_len;
    char         why[LINE_LEN];    /* the modem's last note, said if it stops */
    bool         why_bad;          /* that note reads like an error */
    bool         after_panic;      /* the next line is a crash's message */
    lv_timer_t  *timer;

    char         mycall[16];
    link_state_t link;
    char         remote[16];
    int          bps;
    bool         busy;
    uint32_t     timeouts_seen;

    char         log[LOG_LINES][LINE_LEN];
    int          log_n;
    int          review;           /* the knob's line, -1: none yet */
} S;

static lv_obj_t *status_label;
static lv_obj_t *log_label;

/***** Labels *****/

static const char *start_label(void) {
    return S.running ? "Stop" : "Start";
}

static const char *bw_label(void) {
    static char buf[24];

    snprintf(buf, sizeof(buf), "BW:\n%d Hz", bw_now());
    return buf;
}

static const char *network_label(void) {
    return S.network ? "Network:\nOn" : "Network:\nOff";
}

static const char *drive_label(void) {
    static char buf[24];

    snprintf(buf, sizeof(buf), "TX level:\n%d dB", (int)param_i_get(cfg.winlink.drive()));
    return buf;
}

static const char *registered_label(void) {
    return param_i_get(cfg.winlink.registered()) ? "Speeds:\nRegistered" : "Speeds:\nFree";
}

static const char *modem_label(void) {
    static char buf[24];

    snprintf(buf, sizeof(buf), "Modem:\n%s", cur_modem()->name);
    return buf;
}

/***** Text *****/

/* printf onto the end of out (size n, *o used so far), never past it. */
static void append(char *out, size_t n, size_t *o, const char *fmt, ...) __attribute__((format(printf, 4, 5)));
static void append(char *out, size_t n, size_t *o, const char *fmt, ...) {
    va_list ap;

    if (*o >= n - 1) {
        return;
    }
    va_start(ap, fmt);
    int r = vsnprintf(out + *o, n - *o, fmt, ap);
    va_end(ap);
    if (r > 0) {
        *o += (size_t)r;
        if (*o > n - 1) {
            *o = n - 1;
        }
    }
}

/* A callsign as it should be spoken: "VE3XYZ" -> "V E 3 X Y Z". */
static void say_call(const char *call, char *out, size_t n) {
    voice_text_decoded(call, out, n);
}

/* The radio's address on the Wi-Fi (its first IPv4 address other than
 * loopback), "" if none. */
static void local_ip(char *out, size_t n) {
    struct ifaddrs *ifs, *i;

    out[0] = '\0';
    if (getifaddrs(&ifs) != 0) {
        return;
    }
    for (i = ifs; i; i = i->ifa_next) {
        if (i->ifa_addr && i->ifa_addr->sa_family == AF_INET && !(i->ifa_flags & IFF_LOOPBACK) &&
            (i->ifa_flags & IFF_UP)) {
            inet_ntop(AF_INET, &((struct sockaddr_in *)i->ifa_addr)->sin_addr, out, n);
            break;
        }
    }
    freeifaddrs(ifs);
}

/* "192.168.1.20" -> "192 dot 168 dot 1 dot 20": read as an address. */
static void spoken_ip(const char *ip, char *out, size_t n) {
    size_t o = 0;

    out[0] = '\0';
    for (const char *p = ip; *p; p++) {
        if (*p == '.') {
            append(out, n, &o, " dot ");
        } else {
            append(out, n, &o, "%c", *p);
        }
    }
}

static void status_text(char *out, size_t n, bool spoken) {
    char   ip[INET_ADDRSTRLEN], sip[64], call[64];
    size_t o = 0;

    out[0] = '\0';
    if (!S.running) {
        append(out, n, &o, "Winlink stopped. Modem %s, bandwidth %d hertz. Network access %s.", cur_modem()->name, bw_now(),
               S.network ? "on" : "off");
        return;
    }

    append(out, n, &o, "Winlink running, %s. ", S.m->name);
    switch (S.link) {
        case LINK_CONNECTED:
            if (spoken) {
                say_call(S.remote, call, sizeof(call));
            } else {
                snprintf(call, sizeof(call), "%s", S.remote);
            }
            append(out, n, &o, "Connected to %s", call);
            if (S.bps > 0) {
                append(out, n, &o, ", %d bits per second", S.bps);
            }
            append(out, n, &o, ". ");
            break;
        case LINK_CALLING:
            append(out, n, &o, "Calling. ");
            break;
        default:
            append(out, n, &o, "Not connected%s. ", S.busy ? ", channel busy" : "");
            break;
    }
    append(out, n, &o, "Bandwidth %d hertz%s. ", bw_now(),
           S.m == &modems[MODEM_VARA] && param_i_get(cfg.winlink.registered()) ? ", registered speeds" : "");

    local_ip(ip, sizeof(ip));
    if (!S.network) {
        append(out, n, &o, "Network access off: Pat's web page is on the radio only.");
    } else if (!ip[0]) {
        append(out, n, &o, "Network access on, but the radio has no network address. Is Wi-Fi on?");
    } else if (spoken) {
        spoken_ip(ip, sip, sizeof(sip));
        append(out, n, &o, "Network access on. Pat's web page is at %s, port %d.", sip, PAT_PORT);
    } else {
        append(out, n, &o, "Network access on. Pat: http://%s:%d", ip, PAT_PORT);
    }
}

static void show(void) {
    char text[384];

    if (!status_label) {
        return;
    }
    status_text(text, sizeof(text), false);
    lv_label_set_text(status_label, text);

    char   all[LOG_LINES * (LINE_LEN + 1)];
    size_t o = 0;

    all[0] = '\0';
    for (int i = 0; i < S.log_n; i++) {
        append(all, sizeof(all), &o, "%s\n", S.log[i]);
    }
    lv_label_set_text(log_label, all);
}

/* Adds a line to the window's list of events (newest last). */
static void log_line(const char *text) {
    if (S.log_n == LOG_LINES) {
        memmove(S.log[0], S.log[1], sizeof(S.log[0]) * (LOG_LINES - 1));
        S.log_n--;
    }
    snprintf(S.log[S.log_n++], LINE_LEN, "%s", text);
    S.review = -1;
}

static void event(const char *shown, const char *spoken) {
    log_line(shown);
    show();
    if (spoken) {
        voice_say_text_fmt("%s", spoken);
    }
}

/***** The modem's output *****/

/* Keeps what the modem said last, for a stop: without leading spaces. An
 * untagged line only if there's nothing yet. */
static void set_why(const char *text, bool untagged) {
    if (untagged && S.why[0]) {
        return;
    }
    while (*text == ' ') {
        text++;
    }
    snprintf(S.why, sizeof(S.why), "%s", text);
}

/* xara: "xara: ..." are its own messages. Time-stamped lines ("    14.980
 * < CONNECTED ...") are its client's traffic, seen by the tap instead. */
static void xara_line(char *line) {
    char *p = line;

    while (*p == ' ') {
        p++;
    }

    if (!strncmp(p, "xara:", 5)) {
        /* Its own notes: errors, mostly. Shown; the last is said by the
         * exit handler if it then stops. */
        log_line(p);
        show();
        set_why(p + 5, false);
        return;
    }

    /* Not its own notes nor a time-stamped line: what comes before xara
     * sets up its log (a bad option: the error, then the usage), or a
     * crash ("thread 'main' panicked at ...", then the message). The
     * first such line, or a crash's message, is the reason. */
    if (*p && !isdigit((unsigned char)*p) && strncmp(p, "xara ", 5) != 0) {
        if (!strncmp(p, "thread '", 8) && strstr(p, "panicked")) {
            S.after_panic = true;
            return;
        }
        if (S.after_panic) {
            S.after_panic = false;
            char crashed[LINE_LEN];

            snprintf(crashed, sizeof(crashed), "crashed: %s", p);
            log_line(crashed);
            show();
            set_why(crashed, false);
            return;
        }
        if (line == p && strncmp(p, "usage:", 6) != 0 && strncmp(p, "see ", 4) != 0 &&
            strncmp(p, "note:", 5) != 0 && !S.why[0]) {
            log_line(p);
            show();
            set_why(p, true);
        }
    }
}

/* The others log a great deal; for a stop, the last line that
 * reads like an error ("[ERR]", "error", "failed"...), or else the last
 * line. Without colour codes, and without the time and the tags in
 * front: Mercury's "2026-12-19 10:49:21.795 [+0.006s] [ERR] [audio] ",
 * Data2G's "2026-12-29 02:46:08,092 ERROR ". */
static void log_line_of(char *line) {
    char *p = line, *o = line;

    /* Colour: ESC [ ... letter */
    while (*p) {
        if (*p == '\x1b') {
            p++;
            if (*p == '[') {
                p++;
                while (*p && !isalpha((unsigned char)*p)) {
                    p++;
                }
                if (*p) {
                    p++;
                }
            }
        } else {
            *o++ = *p++;
        }
    }
    *o = '\0';

    p = line;
    while (*p && (isdigit((unsigned char)*p) || strchr(":.,- ", *p))) {
        p++;
    }

    bool  bad = false;
    char *close;

    static const struct {
        const char *word;
        bool        bad;
    } levels[] = {{"INFO ", false}, {"WARNING ", false}, {"ERROR ", true}, {"CRITICAL ", true}};
    for (size_t i = 0; i < sizeof(levels) / sizeof(levels[0]); i++) {
        size_t len = strlen(levels[i].word);
        if (!strncmp(p, levels[i].word, len)) {
            p += len;
            bad = levels[i].bad;
            break;
        }
    }
    while (*p == '[' && (close = strchr(p, ']'))) {
        if (!strncasecmp(p, "[ERR", 4) || !strncasecmp(p, "[FATAL", 6) || !strncasecmp(p, "[CRIT", 5)) {
            bad = true;
        }
        p = close + 1;
        while (*p == ' ') {
            p++;
        }
    }
    if (!*p) {
        return;
    }
    if (!bad) {
        static const char *const words[] = {"error", "fail", "fatal", "cannot", "can't", "unable", "not found",
                                            "denied", "refused", "no such"};

        for (size_t i = 0; i < sizeof(words) / sizeof(words[0]) && !bad; i++) {
            bad = strcasestr(p, words[i]) != NULL;
        }
    }
    if (bad) {
        snprintf(S.why, sizeof(S.why), "%s", p);
        S.why_bad = true;
    } else if (!S.why_bad) {
        snprintf(S.why, sizeof(S.why), "%s", p);
    }
}

static void modem_line(char *line) {
    if (S.m == &modems[MODEM_VARA]) {
        xara_line(line);
    } else {
        log_line_of(line);
    }
}

static void read_modem(void) {
    char buf[512];

    for (;;) {
        ssize_t n = read(S.modem_out, buf, sizeof(buf));

        if (n <= 0) {
            return; /* nothing now (EAGAIN), or it closed: the exit is seen by waitpid */
        }
        for (ssize_t i = 0; i < n; i++) {
            if (buf[i] == '\n' || buf[i] == '\r') {
                if (S.partial_len > 0) {
                    S.partial[S.partial_len] = '\0';
                    modem_line(S.partial);
                    S.partial_len = 0;
                }
            } else if (S.partial_len < sizeof(S.partial) - 1) {
                S.partial[S.partial_len++] = buf[i];
            }
        }
    }
}

/***** What the modem and its client say to each other (winlink_tap.c) *****/

/* "VE3XYZ-7" from the start of s: a callsign, at most n - 1 long. */
static void take_call(const char *s, char *out, size_t n) {
    size_t len = 0;

    while (s[len] && s[len] != ' ' && len < n - 1) {
        len++;
    }
    snprintf(out, n, "%.*s", (int)len, s);
}

static void calling(const char *target) {
    char call[64], text[96];

    take_call(target, S.remote, sizeof(S.remote));
    if (!S.remote[0]) {
        return;
    }
    S.link = LINK_CALLING;
    say_call(S.remote, call, sizeof(call));
    snprintf(text, sizeof(text), "Calling %s", call);
    snprintf(call, sizeof(call), "Calling %s", S.remote);
    event(call, text);
}

static void connected(const char *remote, bool incoming, const char *shown) {
    char call[64], text[96];

    take_call(remote, S.remote, sizeof(S.remote));
    S.link = LINK_CONNECTED;
    S.bps  = 0;
    say_call(S.remote, call, sizeof(call));
    snprintf(text, sizeof(text), incoming ? "%s connected" : "Connected to %s", call);
    event(shown, text);
}

static void disconnected(const char *shown) {
    bool was = S.link == LINK_CONNECTED;

    if (S.link == LINK_IDLE) {
        return; /* ARDOP says it twice: DISCONNECTED, then NEWSTATE DISC */
    }
    S.link = LINK_IDLE;
    S.bps  = 0;
    event(shown, was ? "Disconnected" : "No connection");
}

/* VARA (xara, Mercury, Data2G). To the modem "CONNECT MYCALL TARGET"; from it
 * "CONNECTED A B 2300" (A called B), "DISCONNECTED", "BUSY ON|OFF",
 * "BITRATE (4) 175 bps". */
static void vara_line(const char *p, bool from_modem) {
    if (!from_modem) {
        if (!strncmp(p, "CONNECT ", 8)) {
            const char *target = strchr(p + 8, ' ');

            if (target) {
                calling(target + 1);
            }
        }
        return;
    }
    if (!strncmp(p, "CONNECTED ", 10)) {
        char a[16] = "", b[16] = "";

        sscanf(p + 10, "%15s %15s", a, b);
        /* The other station is whichever isn't us. */
        bool incoming = strcasecmp(a, S.mycall) != 0;

        connected(incoming ? a : b, incoming, p);
    } else if (!strncmp(p, "DISCONNECTED", 12)) {
        disconnected(p);
    } else if (!strncmp(p, "BITRATE", 7)) {
        int level, bps;

        if (sscanf(p, "BITRATE (%d) %d", &level, &bps) == 2) {
            S.bps = bps;
            show();
        }
    } else if (!strncmp(p, "BUSY ON", 7)) {
        S.busy = true;
    } else if (!strncmp(p, "BUSY OFF", 8)) {
        S.busy = false;
    }
}

/* ARDOP (ardopcf). To the modem "ARQCALL TARGET 5"; from it "CONNECTED
 * REMOTE 500" (either way round: ours if we were calling), "DISCONNECTED"
 * and "NEWSTATE DISC", "BUSY TRUE|FALSE". */
static void ardop_line(const char *p, bool from_modem) {
    if (!from_modem) {
        if (!strncmp(p, "ARQCALL ", 8)) {
            calling(p + 8);
        }
        return;
    }
    if (!strncmp(p, "CONNECTED ", 10)) {
        connected(p + 10, S.link != LINK_CALLING, p);
    } else if (!strncmp(p, "DISCONNECTED", 12) || !strncmp(p, "NEWSTATE DISC", 13)) { /* "NEWSTATE DISC " */
        disconnected(p);
    } else if (!strncmp(p, "BUSY TRUE", 9)) {
        S.busy = true;
    } else if (!strncmp(p, "BUSY FALSE", 10)) {
        S.busy = false;
    }
}

static void read_tap(void) {
    char line[160];
    bool from_modem;

    while (winlink_tap_line(line, sizeof(line), &from_modem)) {
        if (S.m->ardop) {
            ardop_line(line, from_modem);
        } else {
            vara_line(line, from_modem);
        }
    }
}

/***** Running the programs *****/

static pid_t spawn(const char *path, char *const argv[], char *const envp[], int out_fd) {
    posix_spawn_file_actions_t fa;
    pid_t                      pid;

    posix_spawn_file_actions_init(&fa);
    if (out_fd >= 0) {
        posix_spawn_file_actions_adddup2(&fa, out_fd, STDOUT_FILENO);
        posix_spawn_file_actions_adddup2(&fa, out_fd, STDERR_FILENO);
    } else {
        posix_spawn_file_actions_addopen(&fa, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
        posix_spawn_file_actions_addopen(&fa, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
    }
    posix_spawn_file_actions_addopen(&fa, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
#if defined(__GLIBC__) && (__GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 34))
    /* Nothing else of the GUI's open files (its database, sockets...) */
    posix_spawn_file_actions_addclosefrom_np(&fa, 3);
#endif

    int r = posix_spawn(&pid, path, &fa, NULL, argv, envp);

    posix_spawn_file_actions_destroy(&fa);
    return r == 0 ? pid : -1;
}

/* Stops both programs: asked first, together, then made to after 2 s. */
static void end_both(void) {
    pid_t *pids[] = {&S.pat, &S.modem};

    for (int i = 0; i < 2; i++) {
        if (*pids[i] > 0) {
            kill(*pids[i], SIGTERM);
        }
    }
    for (int t = 0; t < 40 && (S.pat > 0 || S.modem > 0); t++) {
        for (int i = 0; i < 2; i++) {
            if (*pids[i] > 0 && waitpid(*pids[i], NULL, WNOHANG) == *pids[i]) {
                *pids[i] = -1;
            }
        }
        if (S.pat > 0 || S.modem > 0) {
            usleep(50000);
        }
    }
    for (int i = 0; i < 2; i++) {
        if (*pids[i] > 0) {
            kill(*pids[i], SIGKILL);
            waitpid(*pids[i], NULL, 0);
            *pids[i] = -1;
        }
    }
}

/* A callsign the programs will take: letters, digits, '/' and '-'. */
static bool valid_call(const char *c) {
    size_t n = strlen(c);

    if (n < 3 || n > 12) {
        return false;
    }
    for (; *c; c++) {
        if (!isalnum((unsigned char)*c) && *c != '/' && *c != '-') {
            return false;
        }
    }
    return true;
}

static bool valid_grid(const char *g) {
    size_t n = strlen(g);

    if (n != 4 && n != 6 && n != 8) {
        return false;
    }
    for (; *g; g++) {
        if (!isalnum((unsigned char)*g)) {
            return false;
        }
    }
    return true;
}

static void stop_modem(void);

/* How a program ended, from waitpid: "exit code 1", "killed by signal 11,
 * Segmentation fault". */
static void exit_text(int status, char *out, size_t n) {
    if (WIFSIGNALED(status)) {
        snprintf(out, n, "killed by signal %d, %s", WTERMSIG(status), strsignal(WTERMSIG(status)));
    } else if (WIFEXITED(status)) {
        snprintf(out, n, "exit code %d", WEXITSTATUS(status));
    } else {
        snprintf(out, n, "status %d", status);
    }
}

/* The last line of a file (its last 1 KB), without a Go log's
 * "2026/11/06 19:50:01 " in front. Empty if none. */
static void last_line(const char *path, char *out, size_t n) {
    char buf[1024];
    int  fd = open(path, O_RDONLY | O_CLOEXEC);

    out[0] = '\0';
    if (fd < 0) {
        return;
    }
    off_t   end = lseek(fd, 0, SEEK_END);
    off_t   at  = end > (off_t)sizeof(buf) - 1 ? end - (off_t)sizeof(buf) + 1 : 0;
    ssize_t got = pread(fd, buf, sizeof(buf) - 1, at);

    close(fd);
    if (got <= 0) {
        return;
    }
    buf[got] = '\0';
    while (got > 0 && (buf[got - 1] == '\n' || buf[got - 1] == '\r' || buf[got - 1] == ' ')) {
        buf[--got] = '\0';
    }
    char *line = strrchr(buf, '\n');

    line = line ? line + 1 : buf;
    int y, mo, d, h, mi, sec, skip = 0;

    if (sscanf(line, "%4d/%2d/%2d %2d:%2d:%2d %n", &y, &mo, &d, &h, &mi, &sec, &skip) == 6 && skip > 0) {
        line += skip;
    }
    snprintf(out, n, "%s", line);
}

static void timer_cb(lv_timer_t *t) {
    (void)t;

    if (!S.running) {
        return;
    }
    read_modem();
    read_tap();

    uint32_t to = winlink_rig_timeouts();

    if (to != S.timeouts_seen) {
        S.timeouts_seen = to;
        event("Transmit stopped: stuck for 45 s", "Transmit stopped, it was stuck");
    }

    /* Only our own two: the GUI has other children (pactl...), whose
     * exits are theirs to collect. */
    int status;

    if (S.modem > 0 && waitpid(S.modem, &status, WNOHANG) == S.modem) {
        char        how[64], shown[LINE_LEN], said[LINE_LEN * 2 + 96];
        const char *name = S.m->name;

        S.modem = -1;
        read_modem(); /* its last words */
        stop_modem();
        exit_text(status, how, sizeof(how));
        snprintf(shown, sizeof(shown), "%s stopped: %s", name, how);
        if (S.why[0]) {
            char spoken[LINE_LEN * 2];

            if (S.m != &modems[MODEM_VARA]) {
                log_line(S.why); /* xara's notes are in the list already */
            }
            voice_text_decoded(S.why, spoken, sizeof(spoken));
            snprintf(said, sizeof(said), "%s stopped, %s. Its last words: %s", name, how, spoken);
        } else {
            snprintf(said, sizeof(said), "%s stopped, %s. It said nothing about why.", name, how);
        }
        event(shown, said);
        return;
    }
    if (S.pat > 0 && waitpid(S.pat, &status, WNOHANG) == S.pat) {
        char how[64], last[LINE_LEN], shown[LINE_LEN], said[LINE_LEN * 3 + 96];

        S.pat = -1;
        stop_modem();
        exit_text(status, how, sizeof(how));
        last_line(PAT_OUT, last, sizeof(last));
        if (last[0]) {
            char spoken[LINE_LEN * 2];

            log_line(last);
            voice_text_decoded(last, spoken, sizeof(spoken));
            snprintf(said, sizeof(said), "Pat stopped, %s. Its last words: %s. Winlink stopped.", how, spoken);
        } else {
            snprintf(said, sizeof(said), "Pat stopped, %s. Winlink stopped.", how);
        }
        snprintf(shown, sizeof(shown), "Pat stopped: %s", how);
        event(shown, said);
        return;
    }
}

/* environ without the variables starting with any of drop (a NULL-ended
 * list: "PAT_" for all of Pat's, "PULSE_SINK=" for that one), and with the
 * extra ones that aren't NULL. NULL if out of memory; free() it. */
static bool dropped(const char *var, const char *const drop[]) {
    for (size_t i = 0; drop[i]; i++) {
        if (!strncmp(var, drop[i], strlen(drop[i]))) {
            return true;
        }
    }
    return false;
}

static char **env_with(const char *const drop[], char *const extra[], size_t n_extra) {
    size_t n_env = 0;

    while (environ[n_env]) {
        n_env++;
    }

    char **envp = calloc(n_env + n_extra + 1, sizeof(char *));
    size_t k    = 0;

    if (!envp) {
        return NULL;
    }
    for (size_t i = 0; i < n_env; i++) {
        if (!dropped(environ[i], drop)) {
            envp[k++] = environ[i];
        }
    }
    for (size_t i = 0; i < n_extra; i++) {
        if (extra[i]) {
            envp[k++] = extra[i];
        }
    }
    envp[k] = NULL;
    return envp;
}

/* Mercury's settings for this run: the transmit level, and time for Pat
 * to key the radio when Mercury asks, before its audio starts. No
 * message store (it would write to the card all along). */
#define MERCURY_TX_DELAY_MS 100

static bool write_mercury_ini(int drive_db) {
    FILE *f = fopen(MERCURY_INI, "we");

    if (!f) {
        return false;
    }
    fprintf(f,
            "; Written by the Winlink window at each start: changes here are lost.\n"
            "[main]\nui_enabled = false\n\n"
            "[ptt]\nmethod = none\n\n"
            "[audio]\ntx_gain_db = %d.0\ntx_delay_ms = %d\n\n"
            "[store]\nenabled = false\n",
            drive_db, MERCURY_TX_DELAY_MS);
    return fclose(f) == 0;
}

/* ardopcf's drive is a percentage of full scale: -10 dB is 32. */
static int ardop_drive(int drive_db) {
    int pct = (int)(100.0 * pow(10.0, drive_db / 20.0) + 0.5);

    return pct < 1 ? 1 : pct > 100 ? 100 : pct;
}

static pid_t spawn_modem(const modem_t *m, int drive_db, const char *mport, int out_fd) {
    char  bw[8], drive[8], hostcmds[64];
    pid_t pid;

    snprintf(bw, sizeof(bw), "%d", bw_now());
    snprintf(drive, sizeof(drive), "%d", drive_db);

    if (m == &modems[MODEM_VARA]) {
        char *argv[] = {
            "xara",         "--call",      S.mycall,     "--hf",         bw,
            "--audio",      "pulse",       "--capture",  CAPTURE_DEV,    "--playback",
            PLAYBACK_DEV,   "--radio",     "--ptt",      "rigctld:127.0.0.1:4532",
            "--drive-db",   drive,         "--addr",     "127.0.0.1",    "--port",
            (char *)mport,  "--kiss-port", "off",
            param_i_get(cfg.winlink.registered()) ? "--registered" : NULL,
            NULL,
        };

        return spawn(m->bin, argv, environ, out_fd);
    }

    if (m == &modems[MODEM_MERCURY]) {
        if (!write_mercury_ini(drive_db)) {
            return -1;
        }
        /* Its bandwidth is Pat's to set, as for VARA. */
        char *argv[] = {
            "mercury", "-C", MERCURY_INI, "-x", "pulse", "-i", CAPTURE_DEV, "-o", PLAYBACK_DEV, "-p", (char *)mport, NULL,
        };

        return spawn(m->bin, argv, environ, out_fd);
    }

    /* The other two use PulseAudio's default devices: pointed at the
     * radio's. */
    char  src[96], sink[96];
    char *extra[] = {src, sink};

    snprintf(src, sizeof(src), "PULSE_SOURCE=%s", CAPTURE_DEV);
    snprintf(sink, sizeof(sink), "PULSE_SINK=%s", PLAYBACK_DEV);
    snprintf(hostcmds, sizeof(hostcmds), "DRIVELEVEL %d", ardop_drive(drive_db));

    static const char *const drop[] = {"PULSE_SOURCE=", "PULSE_SINK=", NULL};
    char                   **envp   = env_with(drop, extra, 2);
    if (!envp) {
        return -1;
    }
    if (m == &modems[MODEM_DATA2G]) {
        /* Its own advice for slow computers: a cheaper decode, one core
         * left for the radio, and the other station told that a reply
         * here takes up to 3 s, not 1 (--t-turn: our patch). Pat keys the
         * radio: 200 ms for that before the audio. It's on the radio only;
         * its bandwidth is Pat's to set. */
        char *argv[] = {
            "data2g-host", "--config",         DATA_DIR "/data2g.conf", "--mycall",          S.mycall,
            "--listen",    "127.0.0.1",        "--command-port",        (char *)mport,       "--kiss-port",
            "8110",        "--no-rig",         "--output-volume",       drive,               "--ptt-on-delay-ms",
            "200",         "--no-drop-fronts", "--decoder-effort",      "20",                "--dd-budget",
            "0.5",         "--threads",        "3",                     "--t-turn",          "3",
            NULL,
        };
        pid = spawn(m->bin, argv, envp, out_fd);
        free(envp);
        if (pid > 0) {
            setpriority(PRIO_PROCESS, (id_t)pid, 5); /* the radio's own work first */
        }
        return pid;
    }
    /* ardopcf. Pat sets its callsign and bandwidth. */
    char  *argv[] = {"ardopcf", "--nologfile", "--hostcommands", hostcmds, (char *)mport, "pulse", "pulse", NULL};

    pid = spawn(m->bin, argv, envp, out_fd);
    free(envp);
    return pid;
}

static bool start_modem(void) {
    const char    *call = PARAM_T_GET(cfg.callsign());
    const char    *grid = PARAM_T_GET(cfg.qth());
    const modem_t *m    = cur_modem();
    char           addr[16], mport[8], text[96];

    if (!valid_call(call)) {
        event("Set your call sign first (APP, Callsign)", "Set your call sign first, in the Callsign app.");
        return false;
    }
    if (access(m->bin, X_OK) != 0 || access(PAT_BIN, X_OK) != 0) {
        snprintf(text, sizeof(text), "%s or Pat is missing from this firmware.", m->name);
        event(text, text);
        return false;
    }
    if (!winlink_rig_start()) {
        event("Rig control port 4532 is in use", "Can't start: rig control port in use.");
        return false;
    }

    snprintf(addr, sizeof(addr), "%s", S.network ? "0.0.0.0" : "127.0.0.1");
    if (!winlink_tap_start(addr, m->port, m->port + MODEM_OFFSET)) {
        winlink_rig_stop();
        snprintf(text, sizeof(text), "Modem port %d or %d is in use", m->port, m->port + 1);
        event(text, "Can't start: the modem's port is in use.");
        return false;
    }
    S.m = m;

    snprintf(S.mycall, sizeof(S.mycall), "%s", call);
    for (char *c = S.mycall; *c; c++) {
        *c = (char)toupper((unsigned char)*c);
    }

    int b = param_i_get(cfg.winlink.bw());

    b = b >= 0 && b < 3 ? b : 1;

    /* Radio: digital USB, a filter for the bandwidth, FT8's power limit. */
    cparam_i_set(cfg.cur.mode(), x6100_mode_usb_dig);
    cparam_i_set(cfg.filter.low(), m->filter_low[b]);
    cparam_i_set(cfg.filter.high(), m->filter_high[b]);
    if (param_f_get(cfg.pwr()) > MAX_PWR) {
        radio_set_pwr(MAX_PWR);
        msg_update_text_fmt("Power was limited to %0.0fW", MAX_PWR);
    }

    mkdir(DATA_DIR, 0700);

    /* The modem */
    int fds[2];

    if (pipe2(fds, O_CLOEXEC) != 0) {
        stop_modem();
        return false;
    }
    snprintf(mport, sizeof(mport), "%d", m->port + MODEM_OFFSET);
    S.modem = spawn_modem(m, (int)param_i_get(cfg.winlink.drive()), mport, fds[1]);
    close(fds[1]);
    if (S.modem < 0) {
        close(fds[0]);
        stop_modem();
        snprintf(text, sizeof(text), "%s didn't start.", m->name);
        event(text, text);
        return false;
    }
    S.modem_out = fds[0];
    fcntl(S.modem_out, F_SETFL, fcntl(S.modem_out, F_GETFL) | O_NONBLOCK);
    S.partial_len = 0;
    S.why[0]      = '\0';
    S.why_bad     = false;
    S.after_panic = false;

    /* Pat: settings for this run in its environment. It reaches the
     * modem through the tap, on the radio. xara keys the radio itself;
     * for the others Pat does, when the modem asks. */
    char env_call[48], env_grid[48], env_http[64], env_addr[64], env_bw[48], env_bwf[48], http_addr[32];
    bool vara = !m->ardop;
    bool pat_keys = m != &modems[MODEM_VARA];
    char *extra[] = {
        env_call, env_http, env_addr, env_bw,
        vara ? "PAT_VARAHF_RIG=x6100" : "PAT_ARDOP_RIG=x6100",
        vara ? (pat_keys ? "PAT_VARAHF_PTTCONTROL=true" : "PAT_VARAHF_PTTCONTROL=false") : "PAT_ARDOP_PTTCONTROL=true",
        vara ? NULL : env_bwf,
        "PAT_HAMLIB_RIGS_x6100_ADDRESS=127.0.0.1:4532",
        "PAT_HAMLIB_RIGS_x6100_NETWORK=tcp",
        valid_grid(grid) ? env_grid : NULL,
    };

    snprintf(http_addr, sizeof(http_addr), "%s:%d", addr, PAT_PORT);
    snprintf(env_call, sizeof(env_call), "PAT_MYCALL=%s", S.mycall);
    snprintf(env_grid, sizeof(env_grid), "PAT_LOCATOR=%s", grid);
    snprintf(env_http, sizeof(env_http), "PAT_HTTPADDR=%s", http_addr);
    if (vara) {
        snprintf(env_addr, sizeof(env_addr), "PAT_VARAHF_ADDR=127.0.0.1:%d", m->port);
        snprintf(env_bw, sizeof(env_bw), "PAT_VARAHF_BANDWIDTH=%d", bw_now());
    } else {
        /* Pat's ARDOP bandwidth: up to this ("2000MAX"), less if the
         * other station wants */
        snprintf(env_addr, sizeof(env_addr), "PAT_ARDOP_ADDR=127.0.0.1:%d", m->port);
        snprintf(env_bw, sizeof(env_bw), "PAT_ARDOP_ARQBANDWIDTH_MAX=%d", bw_now());
        snprintf(env_bwf, sizeof(env_bwf), "PAT_ARDOP_ARQBANDWIDTH_FORCED=false");
    }

    static const char *const drop[] = {"PAT_", NULL};
    char                   **envp   = env_with(drop, extra, sizeof(extra) / sizeof(extra[0]));

    if (!envp) {
        stop_modem();
        return false;
    }

    char *pat_argv[] = {
        "pat",
        "--config",    DATA_DIR "/config.json",
        "--mbox",      DATA_DIR "/mailbox",
        "--log",       DATA_DIR "/pat.log",
        "--event-log", DATA_DIR "/eventlog.json",
        "--forms",     DATA_DIR "/forms",
        "--prehooks",  DATA_DIR "/prehooks",
        "--listen",    vara ? "varahf" : "ardop",
        "http",
        NULL,
    };

    /* Listening for calls too ("--listen"): peer-to-peer, and a gateway
     * calling back. The web address comes from PAT_HTTPADDR. */
    /* Its output kept, for why it stopped: what it says before its log
     * file is open (a bad config) goes only there. */
    int pat_out = open(PAT_OUT, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);

    S.pat = spawn(PAT_BIN, pat_argv, envp, pat_out);
    if (pat_out >= 0) {
        close(pat_out);
    }
    free(envp);
    if (S.pat < 0) {
        stop_modem();
        event("Pat didn't start", "Pat didn't start.");
        return false;
    }

    S.running       = true;
    S.link          = LINK_IDLE;
    S.bps           = 0;
    S.busy          = false;
    S.timeouts_seen = 0;
    return true;
}

static void stop_modem(void) {
    end_both();
    if (S.modem_out >= 0) {
        close(S.modem_out);
        S.modem_out = -1;
    }
    winlink_tap_stop();
    winlink_rig_stop(); /* unkeys */
    S.running = false;
    S.link    = LINK_IDLE;
    buttons_refresh(&btn_start);
}

/* Settings that take effect at start: a running modem is restarted, but
 * not in the middle of a connection. */
static bool can_change(void) {
    if (S.running && S.link != LINK_IDLE) {
        voice_say_text_fmt("Not while connected");
        return false;
    }
    return true;
}

static void restart_if_running(void) {
    if (S.running) {
        stop_modem();
        start_modem();
        buttons_refresh(&btn_start);
    }
    show();
}

/***** Keys *****/

static void start_stop_cb(button_data_t *btn) {
    (void)btn;
    char text[384];

    if (S.running) {
        stop_modem();
        log_line("Stopped");
        show();
        voice_say_text_fmt("Winlink stopped");
        return;
    }
    if (start_modem()) {
        log_line("Started");
        buttons_refresh(&btn_start);
        show();
        status_text(text, sizeof(text), true);
        voice_say_text_fmt("%s", text);
    }
}

static void bw_cb(button_data_t *btn) {
    (void)btn;
    if (!can_change()) {
        return;
    }
    int b   = (param_i_get(cfg.winlink.bw()) + 1) % 3;
    int was = bw_now();
    if (cur_modem()->bw_hz[b] == was) {
        b = (b + 1) % 3; /* the same again (Data2G has two) */
    }
    param_i_set(cfg.winlink.bw(), b);
    buttons_refresh(&btn_bw);
    restart_if_running();
    voice_say_text_fmt("Bandwidth %d hertz", bw_now());
}

static void network_cb(button_data_t *btn) {
    (void)btn;
    if (!can_change()) {
        return;
    }
    S.network = !S.network;
    buttons_refresh(&btn_network);
    restart_if_running();

    char ip[INET_ADDRSTRLEN], sip[64];

    local_ip(ip, sizeof(ip));
    if (!S.network) {
        voice_say_text_fmt("Network access off. Only the radio can reach Pat and the modem.");
    } else if (ip[0]) {
        spoken_ip(ip, sip, sizeof(sip));
        voice_say_text_fmt("Network access on. Anyone on this network can reach Pat and the modem. Pat's web page "
                           "is at %s, port %d%s.",
                           sip, PAT_PORT, S.running ? "" : ", once Winlink is started");
    } else {
        voice_say_text_fmt("Network access on, but the radio has no network address. Is Wi-Fi on?");
    }
}

static void drive_cb(button_data_t *btn) {
    (void)btn;
    if (!can_change()) {
        return;
    }
    /* -30 to 0 dB in 5 dB steps, then round again */
    int d = param_i_get(cfg.winlink.drive()) + 5;

    if (d > 0) {
        d = -30;
    }
    param_i_set(cfg.winlink.drive(), d);
    buttons_refresh(&btn_drive);
    restart_if_running();
    voice_say_text_fmt("Transmit level %d decibels", d);
}

static void registered_cb(button_data_t *btn) {
    (void)btn;
    if (!can_change()) {
        return;
    }
    bool on = !param_i_get(cfg.winlink.registered());

    param_i_set(cfg.winlink.registered(), on);
    buttons_refresh(&btn_registered);
    restart_if_running();
    voice_say_text_fmt(on ? "Registered speeds, for VARA licence holders%s" : "Free speeds%s",
                       cur_modem() == &modems[MODEM_VARA] ? "" : ". Only for the VARA modem");
}

static void modem_cb(button_data_t *btn) {
    (void)btn;
    if (!can_change()) {
        return;
    }
    int m = (param_i_get(cfg.winlink.modem()) + 1) % MODEM_COUNT;

    param_i_set(cfg.winlink.modem(), m);
    buttons_refresh(&btn_modem);
    buttons_refresh(&btn_bw); /* ARDOP's bandwidths are its own */
    restart_if_running();

    static const char *const what[MODEM_COUNT] = {
        [MODEM_VARA]    = "VARA HF, through the xara modem. Reaches VARA gateways.",
        [MODEM_MERCURY] = "Mercury, the open source modem. Only gateways that run Mercury.",
        [MODEM_ARDOP]   = "ARDOP. Reaches ARDOP gateways.",
        [MODEM_DATA2G]  = "Data 2 G, experimental. Only stations that run Data 2 G, version 1.",
    };

    voice_say_text_fmt("Modem %s Bandwidth %d hertz.", what[m], bw_now());
}

static void status_cb(button_data_t *btn) {
    (void)btn;
    dialog_winlink_say_status();
}

void dialog_winlink_say_status(void) {
    char text[384];

    status_text(text, sizeof(text), true);
    voice_say_requested(text);
}

static void key_cb(lv_event_t *e) {
    uint32_t key = *((uint32_t *)lv_event_get_param(e));

    switch (key) {
        case LV_KEY_ESC:
            dialog_destruct(&dialog);
            break;

        /* Multi-function knob: read the events, newest first. */
        case LV_KEY_RIGHT:
        case LV_KEY_DOWN:
        case LV_KEY_LEFT:
        case LV_KEY_UP: {
            if (S.log_n == 0) {
                voice_say_text_fmt("No events yet");
                break;
            }
            bool older = (key == LV_KEY_LEFT || key == LV_KEY_UP);

            if (S.review < 0) {
                S.review = S.log_n - 1;
            } else if (older) {
                S.review = S.review > 0 ? S.review - 1 : 0;
            } else {
                S.review = S.review < S.log_n - 1 ? S.review + 1 : S.log_n - 1;
            }

            char spoken[192];
            voice_text_decoded(S.log[S.review], spoken, sizeof(spoken));
            voice_say_text_fmt("%s", spoken);
            break;
        }

        case LV_KEY_ENTER:
            dialog_winlink_say_status();
            break;

        case KEY_VOL_LEFT_EDIT:
        case KEY_VOL_LEFT_SELECT:
            radio_change_vol(-1);
            break;

        case KEY_VOL_RIGHT_EDIT:
        case KEY_VOL_RIGHT_SELECT:
            radio_change_vol(1);
            break;
    }
}

/***** Window *****/

static void construct_cb(lv_obj_t *parent) {
    dialog.obj = dialog_init(parent);

    memset(S.log, 0, sizeof(S.log));
    S.log_n    = 0;
    S.review   = -1;
    S.network  = false;
    S.running  = false;
    S.modem     = -1;
    S.pat       = -1;
    S.modem_out = -1;
    S.m         = cur_modem();

    lv_group_add_obj(keyboard_group, dialog.obj);
    lv_obj_add_event_cb(dialog.obj, key_cb, LV_EVENT_KEY, NULL);
    lv_group_focus_obj(dialog.obj);
    lv_group_set_editing(keyboard_group, true);

    status_label = lv_label_create(dialog.obj);
    lv_label_set_long_mode(status_label, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(status_label, 720);
    lv_obj_set_pos(status_label, 30, 24);

    log_label = lv_label_create(dialog.obj);
    lv_label_set_long_mode(log_label, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(log_label, 720);
    lv_obj_set_pos(log_label, 30, 170);
    lv_obj_set_style_text_color(log_label, lv_color_hex(0xAAAAAA), 0);

    /* What was set before comes back on closing, as for FT8. */
    mem_save(MEM_BACKUP_ID);
    lm_set_mode(true);

    S.timer = lv_timer_create(timer_cb, 200, NULL);

    show();
    voice_say_text_fmt("Winlink window. Stopped. Press Start.");
}

static void destruct_cb() {
    if (S.running) {
        stop_modem();
    }
    if (S.timer) {
        lv_timer_del(S.timer);
        S.timer = NULL;
    }
    status_label = NULL;
    log_label    = NULL;
    lv_group_set_editing(keyboard_group, false);

    mem_load(MEM_BACKUP_ID);
    lm_set_mode(false);
}
