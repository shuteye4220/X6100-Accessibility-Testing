/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  X6100 desktop simulator: SDL window and the radio's controls.
 *
 *  The GUI reads its buttons and knobs as Linux input events from
 *  /dev/input/event0..4, and a USB keyboard from its own event device.
 *  Here those are FIFOs in a private folder; PC key presses are written
 *  into them as the same input events, so keypad.c, rotary.cpp,
 *  encoder.c and keyboard.c run unchanged.
 *
 *  Plain keys go to the GUI as a USB keyboard. Keys held with Alt are the
 *  radio's own buttons and knobs (see the table below, or press Alt+H).
 */

#define _GNU_SOURCE

#include "sim_platform.h"
#include "sim_audio.h"
#include "lv_drivers/display/drm.h"
#include "lv_drivers/display/fbdev.h"

#include <SDL2/SDL.h>

#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

/* voice.h is C++-facing; only this is needed. */
extern void voice_say_text_fmt(const char *fmt, ...);

#define SIM_WIDTH   800
#define SIM_HEIGHT  480

/* Written by the launcher into the private /mnt it mounts. */
#define SANDBOX_MARK "/mnt/.x6100-sim"

static SDL_Window   *window;
static SDL_Renderer *renderer;
static SDL_Texture  *texture;
static uint32_t     *framebuf;
static bool          dirty = true;


static char dev_dir[64];
static char dev_paths[SIM_DEV_COUNT][96];
static int  dev_wfd[SIM_DEV_COUNT];
static const char *dev_names[SIM_DEV_COUNT] = {
    "event0", "event1", "event2", "event3", "event4", "kbd"
};

/* ------------------------------------------------------------------ */
/* Key map                                                            */
/* ------------------------------------------------------------------ */

typedef enum { ACT_NONE = 0, ACT_BUTTON, ACT_KNOB, ACT_HELP } act_type_t;

typedef struct {
    SDL_Scancode sc;
    act_type_t   type;
    uint16_t     code;      /* button: input code; knob: device */
    int8_t       dir;       /* knob: +1 / -1 */
    const char  *name;
} radio_key_t;

static const radio_key_t radio_keys[] = {
    /* Front panel */
    { SDL_SCANCODE_G,      ACT_BUTTON, BTN_TRIGGER_HAPPY1,  0, "GEN" },
    { SDL_SCANCODE_A,      ACT_BUTTON, BTN_TRIGGER_HAPPY7,  0, "APP" },
    { SDL_SCANCODE_K,      ACT_BUTTON, BTN_TRIGGER_HAPPY2,  0, "KEY" },
    { SDL_SCANCODE_M,      ACT_BUTTON, BTN_TRIGGER_HAPPY8,  0, "MSG" },
    { SDL_SCANCODE_D,      ACT_BUTTON, BTN_TRIGGER_HAPPY3,  0, "DFN" },
    { SDL_SCANCODE_L,      ACT_BUTTON, BTN_TRIGGER_HAPPY9,  0, "DFL" },
    { SDL_SCANCODE_1,      ACT_BUTTON, BTN_TRIGGER_HAPPY13, 0, "F1" },
    { SDL_SCANCODE_2,      ACT_BUTTON, BTN_TRIGGER_HAPPY14, 0, "F2" },
    { SDL_SCANCODE_3,      ACT_BUTTON, BTN_TRIGGER_HAPPY15, 0, "F3" },
    { SDL_SCANCODE_4,      ACT_BUTTON, BTN_TRIGGER_HAPPY19, 0, "F4" },
    { SDL_SCANCODE_5,      ACT_BUTTON, BTN_TRIGGER_HAPPY20, 0, "F5" },
    { SDL_SCANCODE_Z,      ACT_BUTTON, BTN_TRIGGER_HAPPY25, 0, "LOCK" },
    { SDL_SCANCODE_P,      ACT_BUTTON, KEY_POWER,           0, "POWER" },
    /* Top */
    { SDL_SCANCODE_T,      ACT_BUTTON, BTN_TRIGGER_HAPPY4,  0, "PTT" },
    { SDL_SCANCODE_COMMA,  ACT_BUTTON, BTN_TRIGGER_HAPPY5,  0, "BAND DOWN" },
    { SDL_SCANCODE_PERIOD, ACT_BUTTON, BTN_TRIGGER_HAPPY6,  0, "BAND UP" },
    { SDL_SCANCODE_Q,      ACT_BUTTON, BTN_TRIGGER_HAPPY10, 0, "AM FM" },
    { SDL_SCANCODE_C,      ACT_BUTTON, BTN_TRIGGER_HAPPY11, 0, "CW" },
    { SDL_SCANCODE_S,      ACT_BUTTON, BTN_TRIGGER_HAPPY12, 0, "SSB" },
    { SDL_SCANCODE_B,      ACT_BUTTON, BTN_TRIGGER_HAPPY16, 0, "A B" },
    { SDL_SCANCODE_R,      ACT_BUTTON, BTN_TRIGGER_HAPPY17, 0, "PRE" },
    { SDL_SCANCODE_U,      ACT_BUTTON, BTN_TRIGGER_HAPPY18, 0, "ATU" },
    { SDL_SCANCODE_V,      ACT_BUTTON, BTN_TRIGGER_HAPPY22, 0, "V M" },
    { SDL_SCANCODE_N,      ACT_BUTTON, BTN_TRIGGER_HAPPY23, 0, "AGC" },
    { SDL_SCANCODE_F,      ACT_BUTTON, BTN_TRIGGER_HAPPY24, 0, "FST" },
    /* Knob presses */
    { SDL_SCANCODE_HOME,   ACT_BUTTON, BTN_TRIGGER_HAPPY21, 0, "VOL press" },
    { SDL_SCANCODE_END,    ACT_BUTTON, BTN_TRIGGER_HAPPY27, 0, "MFK press" },
    /* Knobs */
    { SDL_SCANCODE_UP,       ACT_KNOB, SIM_DEV_KNOB_MAIN, +1, "tune up" },
    { SDL_SCANCODE_DOWN,     ACT_KNOB, SIM_DEV_KNOB_MAIN, -1, "tune down" },
    { SDL_SCANCODE_RIGHT,    ACT_KNOB, SIM_DEV_KNOB_VOL,  -1, "VOL right" },
    { SDL_SCANCODE_LEFT,     ACT_KNOB, SIM_DEV_KNOB_VOL,  +1, "VOL left" },
    { SDL_SCANCODE_PAGEUP,   ACT_KNOB, SIM_DEV_KNOB_MFK,  -1, "MFK right" },
    { SDL_SCANCODE_PAGEDOWN, ACT_KNOB, SIM_DEV_KNOB_MFK,  +1, "MFK left" },
    /* Help */
    { SDL_SCANCODE_H,      ACT_HELP, 0, 0, "help" },
};

#define NUM_RADIO_KEYS (sizeof(radio_keys) / sizeof(radio_keys[0]))

static const char help_text[] =
    "Simulator keys. Hold Alt with: "
    "G, General. A, App. K, Key. M, Message. D, D F N. L, D F L. "
    "1 to 5, function buttons F1 to F5. Z, Lock. P, Power. "
    "T, push to talk. Comma and period, band down and up. "
    "Q, A M F M. C, C W. S, S S B. B, A B. R, pre amp. U, tuner. "
    "V, V M. N, A G C. F, fast. "
    "Up and down arrows, main tuning knob, with Shift for bigger steps. "
    "Left and right arrows, VOL knob. Page up and page down, M F K knob. "
    "Home and End, press VOL and M F K. "
    "Keys without Alt act as a USB keyboard. Alt H repeats this.";

/* Which radio key each held PC key started, so its release goes to the
 * same place even if Alt was let go first. */
static const radio_key_t *held[SDL_NUM_SCANCODES];

/* SDL scancodes (USB HID usages) to Linux key codes, for the keyboard. */
static uint16_t linux_code(SDL_Scancode sc) {
    static const uint16_t letters[26] = {
        KEY_A, KEY_B, KEY_C, KEY_D, KEY_E, KEY_F, KEY_G, KEY_H, KEY_I, KEY_J,
        KEY_K, KEY_L, KEY_M, KEY_N, KEY_O, KEY_P, KEY_Q, KEY_R, KEY_S, KEY_T,
        KEY_U, KEY_V, KEY_W, KEY_X, KEY_Y, KEY_Z
    };
    static const uint16_t digits[10] = {
        KEY_1, KEY_2, KEY_3, KEY_4, KEY_5, KEY_6, KEY_7, KEY_8, KEY_9, KEY_0
    };
    static const uint16_t fkeys[12] = {
        KEY_F1, KEY_F2, KEY_F3, KEY_F4, KEY_F5, KEY_F6, KEY_F7, KEY_F8,
        KEY_F9, KEY_F10, KEY_F11, KEY_F12
    };

    if (sc >= SDL_SCANCODE_A && sc <= SDL_SCANCODE_Z) return letters[sc - SDL_SCANCODE_A];
    if (sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_0) return digits[sc - SDL_SCANCODE_1];
    if (sc >= SDL_SCANCODE_F1 && sc <= SDL_SCANCODE_F12) return fkeys[sc - SDL_SCANCODE_F1];

    switch (sc) {
    case SDL_SCANCODE_RETURN:       return KEY_ENTER;
    case SDL_SCANCODE_ESCAPE:       return KEY_ESC;
    case SDL_SCANCODE_BACKSPACE:    return KEY_BACKSPACE;
    case SDL_SCANCODE_TAB:          return KEY_TAB;
    case SDL_SCANCODE_SPACE:        return KEY_SPACE;
    case SDL_SCANCODE_MINUS:        return KEY_MINUS;
    case SDL_SCANCODE_EQUALS:       return KEY_EQUAL;
    case SDL_SCANCODE_LEFTBRACKET:  return KEY_LEFTBRACE;
    case SDL_SCANCODE_RIGHTBRACKET: return KEY_RIGHTBRACE;
    case SDL_SCANCODE_BACKSLASH:    return KEY_BACKSLASH;
    case SDL_SCANCODE_NONUSHASH:    return KEY_BACKSLASH;
    case SDL_SCANCODE_SEMICOLON:    return KEY_SEMICOLON;
    case SDL_SCANCODE_APOSTROPHE:   return KEY_APOSTROPHE;
    case SDL_SCANCODE_GRAVE:        return KEY_GRAVE;
    case SDL_SCANCODE_COMMA:        return KEY_COMMA;
    case SDL_SCANCODE_PERIOD:       return KEY_DOT;
    case SDL_SCANCODE_SLASH:        return KEY_SLASH;
    case SDL_SCANCODE_CAPSLOCK:     return KEY_CAPSLOCK;
    case SDL_SCANCODE_PRINTSCREEN:  return KEY_SYSRQ;
    case SDL_SCANCODE_SCROLLLOCK:   return KEY_SCROLLLOCK;
    case SDL_SCANCODE_PAUSE:        return KEY_PAUSE;
    case SDL_SCANCODE_INSERT:       return KEY_INSERT;
    case SDL_SCANCODE_HOME:         return KEY_HOME;
    case SDL_SCANCODE_PAGEUP:       return KEY_PAGEUP;
    case SDL_SCANCODE_DELETE:       return KEY_DELETE;
    case SDL_SCANCODE_END:          return KEY_END;
    case SDL_SCANCODE_PAGEDOWN:     return KEY_PAGEDOWN;
    case SDL_SCANCODE_RIGHT:        return KEY_RIGHT;
    case SDL_SCANCODE_LEFT:         return KEY_LEFT;
    case SDL_SCANCODE_DOWN:         return KEY_DOWN;
    case SDL_SCANCODE_UP:           return KEY_UP;
    case SDL_SCANCODE_NUMLOCKCLEAR: return KEY_NUMLOCK;
    case SDL_SCANCODE_KP_DIVIDE:    return KEY_KPSLASH;
    case SDL_SCANCODE_KP_MULTIPLY:  return KEY_KPASTERISK;
    case SDL_SCANCODE_KP_MINUS:     return KEY_KPMINUS;
    case SDL_SCANCODE_KP_PLUS:      return KEY_KPPLUS;
    case SDL_SCANCODE_KP_ENTER:     return KEY_KPENTER;
    case SDL_SCANCODE_KP_1:         return KEY_KP1;
    case SDL_SCANCODE_KP_2:         return KEY_KP2;
    case SDL_SCANCODE_KP_3:         return KEY_KP3;
    case SDL_SCANCODE_KP_4:         return KEY_KP4;
    case SDL_SCANCODE_KP_5:         return KEY_KP5;
    case SDL_SCANCODE_KP_6:         return KEY_KP6;
    case SDL_SCANCODE_KP_7:         return KEY_KP7;
    case SDL_SCANCODE_KP_8:         return KEY_KP8;
    case SDL_SCANCODE_KP_9:         return KEY_KP9;
    case SDL_SCANCODE_KP_0:         return KEY_KP0;
    case SDL_SCANCODE_KP_PERIOD:    return KEY_KPDOT;
    case SDL_SCANCODE_NONUSBACKSLASH: return KEY_102ND;
    case SDL_SCANCODE_APPLICATION:  return KEY_COMPOSE;
    case SDL_SCANCODE_LCTRL:        return KEY_LEFTCTRL;
    case SDL_SCANCODE_LSHIFT:       return KEY_LEFTSHIFT;
    case SDL_SCANCODE_LGUI:         return KEY_LEFTMETA;
    case SDL_SCANCODE_RCTRL:        return KEY_RIGHTCTRL;
    case SDL_SCANCODE_RSHIFT:       return KEY_RIGHTSHIFT;
    case SDL_SCANCODE_RGUI:         return KEY_RIGHTMETA;
    default:                        return KEY_RESERVED;
    }
}

/* ------------------------------------------------------------------ */
/* Input devices                                                      */
/* ------------------------------------------------------------------ */

static void send_event(sim_dev_t dev, uint16_t type, uint16_t code, int32_t value) {
    struct input_event ev[2];
    struct timeval     tv;

    if (dev_wfd[dev] < 0) return;

    gettimeofday(&tv, NULL);
    memset(ev, 0, sizeof(ev));
    ev[0].input_event_sec  = tv.tv_sec;
    ev[0].input_event_usec = tv.tv_usec;
    ev[0].type  = type;
    ev[0].code  = code;
    ev[0].value = value;
    ev[1].input_event_sec  = tv.tv_sec;
    ev[1].input_event_usec = tv.tv_usec;
    ev[1].type  = EV_SYN;
    ev[1].code  = SYN_REPORT;

    /* Both in one write: below PIPE_BUF, so atomic. A full pipe (the GUI
     * not reading) just drops the event, it never blocks the window. */
    ssize_t r = write(dev_wfd[dev], ev, sizeof(ev));
    (void)r;
}

static void remove_devices(void) {
    for (int i = 0; i < SIM_DEV_COUNT; i++) {
        if (dev_wfd[i] >= 0) {
            close(dev_wfd[i]);
            dev_wfd[i] = -1;
        }
        if (dev_paths[i][0]) {
            unlink(dev_paths[i]);
        }
    }
    if (dev_dir[0]) {
        rmdir(dev_dir);
        dev_dir[0] = '\0';
    }
}

static bool make_devices(void) {
    const char *tmp = getenv("TMPDIR");

    if (!tmp || strlen(tmp) > 32 || tmp[0] != '/') tmp = "/tmp";
    snprintf(dev_dir, sizeof(dev_dir), "%s/x6100-sim-XXXXXX", tmp);

    /* mkdtemp: a new folder only this user can open (mode 0700). */
    if (!mkdtemp(dev_dir)) {
        perror("x6100-sim: can't make the input device folder");
        dev_dir[0] = '\0';
        return false;
    }

    for (int i = 0; i < SIM_DEV_COUNT; i++) {
        dev_wfd[i] = -1;
    }
    for (int i = 0; i < SIM_DEV_COUNT; i++) {
        snprintf(dev_paths[i], sizeof(dev_paths[i]), "%s/%s", dev_dir, dev_names[i]);
        if (mkfifo(dev_paths[i], 0600) != 0) {
            perror("x6100-sim: mkfifo");
            remove_devices();
            return false;
        }
        /* O_RDWR keeps the FIFO open both ways (Linux), so neither side
         * blocks or sees end-of-file whichever opens first. */
        dev_wfd[i] = open(dev_paths[i], O_RDWR | O_NONBLOCK | O_CLOEXEC);
        if (dev_wfd[i] < 0) {
            perror("x6100-sim: open input FIFO");
            remove_devices();
            return false;
        }
    }
    return true;
}

char *sim_dev_path(sim_dev_t dev) {
    if ((unsigned)dev >= SIM_DEV_COUNT) return NULL;
    return dev_paths[dev];
}

/* ------------------------------------------------------------------ */
/* Display: the same API as lv_drivers/display/drm.c                  */
/* ------------------------------------------------------------------ */

/*
 * The radio's panel is 480 x 800, mounted on its side. Like drm.c this
 * keeps two planes in panel orientation: the primary plane, where the
 * spectrum and waterfall are drawn directly, and the overlay plane, where
 * LVGL draws everything else with transparency over it. LVGL rotates its
 * output itself (sw_rotate, 90 degrees), as on the radio. The window shows
 * the overlay blended over the primary plane, turned back to 800 x 480.
 */

#define PANEL_W SIM_HEIGHT  /* 480 */
#define PANEL_H SIM_WIDTH   /* 800 */

static uint32_t          *plane_primary;
static uint32_t          *plane_overlay;
static uint32_t          *direct_buf;
static lv_disp_draw_buf_t draw_buf_primary;
static lv_disp_draw_buf_t draw_buf_overlay;

static void plane_write(uint32_t *plane, const lv_area_t *area, const uint32_t *src) {
    int32_t w  = area->x2 - area->x1 + 1;
    int32_t x1 = LV_MAX(area->x1, 0);
    int32_t y1 = LV_MAX(area->y1, 0);
    int32_t x2 = LV_MIN(area->x2, PANEL_W - 1);
    int32_t y2 = LV_MIN(area->y2, PANEL_H - 1);

    if (x1 > x2 || y1 > y2) return;

    for (int32_t y = y1; y <= y2; y++) {
        memcpy(&plane[y * PANEL_W + x1],
               src + (y - area->y1) * w + (x1 - area->x1),
               (x2 - x1 + 1) * sizeof(uint32_t));
    }
    dirty = true;
}

static void flush_primary(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color_p) {
    plane_write(plane_primary, area, (const uint32_t *)color_p);
    lv_disp_flush_ready(drv);
}

static void flush_overlay(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color_p) {
    plane_write(plane_overlay, area, (const uint32_t *)color_p);
    lv_disp_flush_ready(drv);
}

static void init_drv(lv_disp_drv_t *drv, lv_disp_draw_buf_t *db,
                     void (*flush)(lv_disp_drv_t *, const lv_area_t *, lv_color_t *)) {
    size_t      px = PANEL_W * PANEL_H;
    lv_color_t *b = calloc(px, sizeof(lv_color_t));

    if (!b) {
        fprintf(stderr, "x6100-sim: out of memory\n");
        exit(1);
    }
    lv_disp_draw_buf_init(db, b, NULL, px);
    lv_disp_drv_init(drv);
    drv->draw_buf = db;
    drv->hor_res  = PANEL_W;
    drv->ver_res  = PANEL_H;
    drv->flush_cb = flush;
}

void drm_init(lv_disp_drv_t *disp_drv_primary, lv_disp_drv_t *disp_drv_overlay) {
    init_drv(disp_drv_primary, &draw_buf_primary, flush_primary);
    init_drv(disp_drv_overlay, &draw_buf_overlay, flush_overlay);
}

void drm_get_sizes(lv_coord_t *width, lv_coord_t *height, uint32_t *dpi) {
    if (width)  *width = PANEL_W;
    if (height) *height = PANEL_H;
    if (dpi)    *dpi = 233;    /* 4" 800 x 480 */
}

bool drm_primary_begin_direct(drm_direct_ctx_t *ctx, uint32_t pixels_needed) {
    if (pixels_needed > PANEL_W * PANEL_H) return false;
    ctx->buf        = (lv_color_t *)direct_buf;
    ctx->max_pixels = PANEL_W * PANEL_H;
    return true;
}

void drm_primary_end_direct(const lv_area_t *area) {
    plane_write(plane_primary, area, direct_buf);
}

static inline uint32_t blend(uint32_t bottom, uint32_t top) {
    uint32_t a = top >> 24;
    if (a == 255) return top | 0xFF000000u;
    if (a == 0)   return bottom | 0xFF000000u;
    uint32_t ia = 255 - a;
    uint32_t rb = ((top & 0xFF00FFu) * a + (bottom & 0xFF00FFu) * ia + 0x800080u) >> 8;
    uint32_t g  = ((top & 0x00FF00u) * a + (bottom & 0x00FF00u) * ia + 0x008000u) >> 8;
    return 0xFF000000u | (rb & 0xFF00FFu) | (g & 0x00FF00u);
}

/* Same as drm.c: the two planes blended, in panel orientation. */
void drm_take_screenshot(uint8_t *buf) {
    uint32_t *out = (uint32_t *)buf;
    for (size_t i = 0; i < PANEL_W * PANEL_H; i++) {
        out[i] = blend(plane_primary[i], plane_overlay[i]);
    }
}

/* Blend, and turn the panel back the right way up for the window. LVGL's
 * 90 degree rotation puts screen (x, y) at panel (y, PANEL_H - 1 - x). */
static void compose(void) {
    for (int y = 0; y < SIM_HEIGHT; y++) {
        uint32_t *row = &framebuf[y * SIM_WIDTH];
        for (int x = 0; x < SIM_WIDTH; x++) {
            size_t i = (size_t)(PANEL_H - 1 - x) * PANEL_W + y;
            row[x] = blend(plane_primary[i], plane_overlay[i]);
        }
    }
}

static void present(void) {
    if (!dirty) return;
    dirty = false;

    compose();
    SDL_UpdateTexture(texture, NULL, framebuf, SIM_WIDTH * sizeof(uint32_t));
    SDL_RenderClear(renderer);
    SDL_RenderCopy(renderer, texture, NULL, NULL);
    SDL_RenderPresent(renderer);
}

void drm_exit(void) {
}

/* main.c's fallback when there's no DRM; never used here. */
void fbdev_init(lv_disp_drv_t *drv) {
    (void)drv;
    fprintf(stderr, "x6100-sim: fbdev is not used in the simulator\n");
    exit(1);
}

/* ------------------------------------------------------------------ */
/* Events                                                             */
/* ------------------------------------------------------------------ */

static const radio_key_t *find_radio_key(SDL_Scancode sc) {
    for (size_t i = 0; i < NUM_RADIO_KEYS; i++) {
        if (radio_keys[i].sc == sc) return &radio_keys[i];
    }
    return NULL;
}

static void on_key(const SDL_KeyboardEvent *k) {
    SDL_Scancode sc = k->keysym.scancode;
    bool         down = (k->type == SDL_KEYDOWN);
    bool         alt = (k->keysym.mod & KMOD_ALT) != 0;

    if ((unsigned)sc >= SDL_NUM_SCANCODES) return;

    /* Alt itself is the simulator's: never passed on as a keyboard key. */
    if (sc == SDL_SCANCODE_LALT || sc == SDL_SCANCODE_RALT) return;

    const radio_key_t *rk = held[sc];

    if (down && !rk && alt) {
        rk = find_radio_key(sc);
        if (!rk) return;    /* other Alt combinations: nothing */
        held[sc] = rk;
    }

    if (rk) {
        switch (rk->type) {
        case ACT_BUTTON:
            if (!k->repeat) {
                send_event(SIM_DEV_KEYPAD, EV_KEY, rk->code, down ? 1 : 0);
            }
            break;

        case ACT_KNOB:
            if (down) {
                int steps = (k->keysym.mod & KMOD_SHIFT) ? 10 : 1;
                send_event((sim_dev_t)rk->code, EV_REL, REL_X, rk->dir * steps);
            }
            break;

        case ACT_HELP:
            if (down && !k->repeat) {
                voice_say_text_fmt("%s", help_text);
            }
            break;

        default:
            break;
        }
        if (!down) held[sc] = NULL;
        return;
    }

    /* A plain key: the USB keyboard. 1 press, 0 release, 2 auto-repeat. */
    uint16_t code = linux_code(sc);
    if (code != KEY_RESERVED) {
        send_event(SIM_DEV_KBD, EV_KEY, code, down ? (k->repeat ? 2 : 1) : 0);
    }
}

void drm_flip(void) {
    SDL_Event e;

    while (SDL_PollEvent(&e)) {
        switch (e.type) {
        case SDL_QUIT:
            raise(SIGTERM);
            break;

        case SDL_KEYDOWN:
        case SDL_KEYUP:
            on_key(&e.key);
            break;

        case SDL_MOUSEWHEEL: {
            /* The wheel turns the main knob; with Shift, bigger steps. */
            int y = e.wheel.y;
            if (e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED) y = -y;
            if (SDL_GetModState() & KMOD_SHIFT) y *= 10;
            if (y) send_event(SIM_DEV_KNOB_MAIN, EV_REL, REL_X, y);
            break;
        }

        case SDL_WINDOWEVENT:
            if (e.window.event == SDL_WINDOWEVENT_EXPOSED ||
                e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
                dirty = true;
            }
            break;

        default:
            break;
        }
    }
    present();
}

/* ------------------------------------------------------------------ */
/* Start and stop                                                     */
/* ------------------------------------------------------------------ */

bool sim_platform_init(void) {
    /* The GUI writes its settings and logs to /mnt, runs shell commands
     * meant for the radio, and talks to D-Bus services. Only inside the
     * launcher's sandbox are those the simulator's own. */
    const char *sb = getenv("X6100_SIM_SANDBOX");
    if (!sb || strcmp(sb, "1") != 0 || access(SANDBOX_MARK, W_OK) != 0) {
        fprintf(stderr,
                "x6100-sim: start the simulator with the x6100-sim launcher, not directly.\n"
                "It gives the GUI a private /mnt and keeps it away from this PC's\n"
                "settings, Wi-Fi, Bluetooth and sound mixer.\n");
        return false;
    }

    if (!make_devices()) return false;

    framebuf      = calloc(SIM_WIDTH * SIM_HEIGHT, sizeof(uint32_t));
    plane_primary = calloc(PANEL_W * PANEL_H, sizeof(uint32_t));
    plane_overlay = calloc(PANEL_W * PANEL_H, sizeof(uint32_t));
    direct_buf    = calloc(PANEL_W * PANEL_H, sizeof(uint32_t));
    if (!framebuf || !plane_primary || !plane_overlay || !direct_buf) {
        fprintf(stderr, "x6100-sim: out of memory\n");
        return false;
    }

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0) {
        fprintf(stderr, "x6100-sim: SDL_Init failed: %s\n", SDL_GetError());
        return false;
    }

    int scale = 1;
    const char *sc = getenv("X6100_SIM_SCALE");
    if (sc) {
        scale = atoi(sc);
        if (scale < 1 || scale > 4) scale = 1;
    }

    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, scale > 1 ? "nearest" : "linear");

    window = SDL_CreateWindow("Xiegu X6100 simulator", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                              SIM_WIDTH * scale, SIM_HEIGHT * scale,
                              SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    if (!window) {
        fprintf(stderr, "x6100-sim: can't open a window: %s\n", SDL_GetError());
        return false;
    }

    renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED);
    if (!renderer) {
        renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    }
    if (!renderer) {
        fprintf(stderr, "x6100-sim: can't draw in the window: %s\n", SDL_GetError());
        return false;
    }
    SDL_RenderSetLogicalSize(renderer, SIM_WIDTH, SIM_HEIGHT);

    texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
                                SIM_WIDTH, SIM_HEIGHT);
    if (!texture) {
        fprintf(stderr, "x6100-sim: SDL_CreateTexture failed: %s\n", SDL_GetError());
        return false;
    }
    SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_NONE);

    /* Before the radio thread starts: the BASE's audio has somewhere to go. */
    sim_audio_start();

    printf("x6100-sim: input devices in %s\n", dev_dir);
    printf("x6100-sim: %s\n", help_text);
    return true;
}

void sim_platform_shutdown(void) {
    sim_audio_stop();
    if (texture)  SDL_DestroyTexture(texture);
    if (renderer) SDL_DestroyRenderer(renderer);
    if (window)   SDL_DestroyWindow(window);
    SDL_Quit();
    remove_devices();
    free(framebuf);
    free(plane_primary);
    free(plane_overlay);
    free(direct_buf);
    framebuf = plane_primary = plane_overlay = direct_buf = NULL;
}
