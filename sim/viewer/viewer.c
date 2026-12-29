/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  X6100 simulator: the window. A program of the PC's own, next to the
 *  radio's GUI, which runs from an unmodified SD card image under QEMU.
 *
 *  Display: the GUI draws into a shared file (sim/arm/sim_display.h) this
 *  creates; each new frame, it shows the two planes blended and turned the
 *  right way up.
 *
 *  Controls: the GUI reads its buttons and knobs as Linux input events from
 *  /dev/input/event0..4, and a USB keyboard from its own event device. The
 *  launcher makes those FIFOs in the image's /dev; PC key presses go into
 *  them as the same events, in the 32-bit ARM layout the GUI reads. Plain
 *  keys are a USB keyboard; keys held with Alt are the radio's own buttons
 *  and knobs (the table below, or Alt+H).
 *
 *  x6100-viewer --display FILE --input DIR [--scale N]
 */

#define _GNU_SOURCE

#include "../arm/sim_display.h"

#include <SDL2/SDL.h>

#include <errno.h>
#include <fcntl.h>
#include <linux/input-event-codes.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

#define WIN_W   SIM_PANEL_H  /* 800 */
#define WIN_H   SIM_PANEL_W  /* 480 */
#define PANEL_W SIM_PANEL_W
#define PANEL_H SIM_PANEL_H

typedef enum {
    DEV_KEYPAD = 0, /* event0: front and top buttons */
    DEV_KNOB_MAIN,  /* event1: main tuning knob */
    DEV_KNOB_VOL,   /* event2: VOL knob */
    DEV_KNOB_MFK,   /* event3: MFK knob */
    DEV_KEYPAD2,    /* event4 */
    DEV_KBD,        /* a USB keyboard: the PC's keyboard */
    DEV_COUNT
} dev_t_;

static const char *dev_files[DEV_COUNT] = {
    "event0", "event1", "event2", "event3", "event4", "by-path/platform-x6100-sim-usb-kbd",
};
static int dev_fd[DEV_COUNT];

/* struct input_event as the radio's 32-bit GUI reads it: 16 bytes. */
typedef struct {
    uint32_t sec;
    uint32_t usec;
    uint16_t type;
    uint16_t code;
    int32_t  value;
} arm_input_event_t;

_Static_assert(sizeof(arm_input_event_t) == 16, "ARM input_event is 16 bytes");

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
    { SDL_SCANCODE_UP,       ACT_KNOB, DEV_KNOB_MAIN, +1, "tune up" },
    { SDL_SCANCODE_DOWN,     ACT_KNOB, DEV_KNOB_MAIN, -1, "tune down" },
    { SDL_SCANCODE_RIGHT,    ACT_KNOB, DEV_KNOB_VOL,  -1, "VOL right" },
    { SDL_SCANCODE_LEFT,     ACT_KNOB, DEV_KNOB_VOL,  +1, "VOL left" },
    { SDL_SCANCODE_PAGEUP,   ACT_KNOB, DEV_KNOB_MFK,  -1, "MFK right" },
    { SDL_SCANCODE_PAGEDOWN, ACT_KNOB, DEV_KNOB_MFK,  +1, "MFK left" },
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
    "Keys without Alt act as a USB keyboard. Alt H shows this again.";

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
/* Input                                                              */
/* ------------------------------------------------------------------ */

static void send_event(int dev, uint16_t type, uint16_t code, int32_t value) {
    arm_input_event_t ev[2];
    struct timeval    tv;

    if (dev_fd[dev] < 0) return;

    gettimeofday(&tv, NULL);
    memset(ev, 0, sizeof(ev));
    ev[0].sec   = (uint32_t)tv.tv_sec;
    ev[0].usec  = (uint32_t)tv.tv_usec;
    ev[0].type  = type;
    ev[0].code  = code;
    ev[0].value = value;
    ev[1].sec   = ev[0].sec;
    ev[1].usec  = ev[0].usec;
    ev[1].type  = EV_SYN;
    ev[1].code  = SYN_REPORT;

    /* Both in one write: below PIPE_BUF, so atomic. A full pipe (the GUI
     * not reading) drops the event; the window never blocks. */
    ssize_t r = write(dev_fd[dev], ev, sizeof(ev));
    (void)r;
}

static bool open_inputs(const char *dir) {
    for (int i = 0; i < DEV_COUNT; i++) {
        char path[512];
        struct stat st;

        snprintf(path, sizeof(path), "%s/%s", dir, dev_files[i]);
        /* O_RDWR keeps the FIFO open both ways (Linux): neither side blocks
         * or sees end-of-file, whichever opens first. */
        dev_fd[i] = open(path, O_RDWR | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW);
        if (dev_fd[i] < 0 || fstat(dev_fd[i], &st) != 0 || !S_ISFIFO(st.st_mode)) {
            fprintf(stderr, "x6100-viewer: %s isn't the launcher's input FIFO\n", path);
            return false;
        }
    }
    return true;
}

/* ------------------------------------------------------------------ */
/* Display                                                            */
/* ------------------------------------------------------------------ */

static sim_display_t *shm;
static uint32_t      *framebuf;

static bool create_display(const char *path) {
    /* A new file only: never one somebody put there. */
    int fd = open(path, O_RDWR | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
    if (fd < 0) {
        fprintf(stderr, "x6100-viewer: can't make %s: %s\n", path, strerror(errno));
        return false;
    }
    if (ftruncate(fd, sizeof(sim_display_t)) != 0) {
        fprintf(stderr, "x6100-viewer: can't size %s: %s\n", path, strerror(errno));
        close(fd);
        return false;
    }
    shm = mmap(NULL, sizeof(sim_display_t), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (shm == MAP_FAILED) {
        shm = NULL;
        fprintf(stderr, "x6100-viewer: can't map %s\n", path);
        return false;
    }
    shm->width   = PANEL_W;
    shm->height  = PANEL_H;
    shm->version = SIM_DISPLAY_VERSION;
    atomic_store(&shm->frame, 0);
    /* Last: the GUI checks it. */
    __atomic_store_n(&shm->magic, SIM_DISPLAY_MAGIC, __ATOMIC_RELEASE);
    return true;
}

static inline uint32_t blend(uint32_t bottom, uint32_t top) {
    uint32_t a = top >> 24;
    if (a == 255) return top | 0xFF000000u;
    if (a == 0) return bottom | 0xFF000000u;
    uint32_t ia = 255 - a;
    uint32_t rb = ((top & 0xFF00FFu) * a + (bottom & 0xFF00FFu) * ia + 0x800080u) >> 8;
    uint32_t g  = ((top & 0x00FF00u) * a + (bottom & 0x00FF00u) * ia + 0x008000u) >> 8;
    return 0xFF000000u | (rb & 0xFF00FFu) | (g & 0x00FF00u);
}

/* Blend, and turn the panel back the right way up. LVGL's 90 degree
 * rotation puts screen (x, y) at panel (y, PANEL_H - 1 - x). */
static void compose(void) {
    for (int y = 0; y < WIN_H; y++) {
        uint32_t *row = &framebuf[y * WIN_W];
        for (int x = 0; x < WIN_W; x++) {
            size_t i = (size_t)(PANEL_H - 1 - x) * PANEL_W + y;
            row[x]   = blend(shm->primary[i], shm->overlay[i]);
        }
    }
}

/* ------------------------------------------------------------------ */
/* Keys                                                               */
/* ------------------------------------------------------------------ */

static const radio_key_t *find_radio_key(SDL_Scancode sc) {
    for (size_t i = 0; i < NUM_RADIO_KEYS; i++) {
        if (radio_keys[i].sc == sc) return &radio_keys[i];
    }
    return NULL;
}

static void show_help(void) {
    printf("x6100-sim: %s\n", help_text);
    fflush(stdout);
}

static void on_key(const SDL_KeyboardEvent *k) {
    SDL_Scancode sc   = k->keysym.scancode;
    bool         down = (k->type == SDL_KEYDOWN);
    bool         alt  = (k->keysym.mod & KMOD_ALT) != 0;

    if ((unsigned)sc >= SDL_NUM_SCANCODES) return;

    /* Alt itself is the simulator's: never passed on as a keyboard key. */
    if (sc == SDL_SCANCODE_LALT || sc == SDL_SCANCODE_RALT) return;

    const radio_key_t *rk = held[sc];

    if (down && !rk && alt) {
        rk = find_radio_key(sc);
        if (!rk) return; /* other Alt combinations: nothing */
        held[sc] = rk;
    }

    if (rk) {
        switch (rk->type) {
        case ACT_BUTTON:
            if (!k->repeat) send_event(DEV_KEYPAD, EV_KEY, rk->code, down ? 1 : 0);
            break;
        case ACT_KNOB:
            if (down) {
                int steps = (k->keysym.mod & KMOD_SHIFT) ? 10 : 1;
                send_event(rk->code, EV_REL, REL_X, rk->dir * steps);
            }
            break;
        case ACT_HELP:
            if (down && !k->repeat) show_help();
            break;
        default:
            break;
        }
        if (!down) held[sc] = NULL;
        return;
    }

    /* A plain key: the USB keyboard. 1 press, 0 release, 2 auto-repeat. */
    uint16_t code = linux_code(sc);
    if (code != KEY_RESERVED) send_event(DEV_KBD, EV_KEY, code, down ? (k->repeat ? 2 : 1) : 0);
}

/* ------------------------------------------------------------------ */

static void usage(void) {
    fprintf(stderr, "usage: x6100-viewer --display FILE --input DIR [--scale 1-4]\n");
    exit(2);
}

int main(int argc, char **argv) {
    const char *display = NULL, *input = NULL;
    int         scale   = 1;

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--display") && i + 1 < argc) display = argv[++i];
        else if (!strcmp(argv[i], "--input") && i + 1 < argc) input = argv[++i];
        else if (!strcmp(argv[i], "--scale") && i + 1 < argc) {
            scale = atoi(argv[++i]);
            if (scale < 1 || scale > 4) scale = 1;
        } else usage();
    }
    if (!display || !input) usage();

    for (int i = 0; i < DEV_COUNT; i++) dev_fd[i] = -1;
    framebuf = calloc(WIN_W * WIN_H, sizeof(uint32_t));
    if (!framebuf || !open_inputs(input) || !create_display(display)) return 1;

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0) {
        fprintf(stderr, "x6100-viewer: SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, scale > 1 ? "nearest" : "linear");

    SDL_Window *window = SDL_CreateWindow("Xiegu X6100 simulator", SDL_WINDOWPOS_CENTERED,
                                          SDL_WINDOWPOS_CENTERED, WIN_W * scale, WIN_H * scale,
                                          SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    if (!window) {
        fprintf(stderr, "x6100-viewer: can't open a window: %s\n", SDL_GetError());
        return 1;
    }
    SDL_Renderer *renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED);
    if (!renderer) renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    if (!renderer) {
        fprintf(stderr, "x6100-viewer: can't draw in the window: %s\n", SDL_GetError());
        return 1;
    }
    SDL_RenderSetLogicalSize(renderer, WIN_W, WIN_H);
    SDL_Texture *texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                             SDL_TEXTUREACCESS_STREAMING, WIN_W, WIN_H);
    if (!texture) {
        fprintf(stderr, "x6100-viewer: SDL_CreateTexture failed: %s\n", SDL_GetError());
        return 1;
    }
    SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_NONE);

    show_help();

    uint32_t shown   = (uint32_t)-1;
    bool     expose  = true;
    bool     running = true;

    while (running) {
        SDL_Event e;
        /* Wake for input at once; otherwise look for a new frame at 60 Hz. */
        if (SDL_WaitEventTimeout(&e, 16)) {
            do {
                switch (e.type) {
                case SDL_QUIT:
                    running = false;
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
                    if (y) send_event(DEV_KNOB_MAIN, EV_REL, REL_X, y);
                    break;
                }
                case SDL_WINDOWEVENT:
                    if (e.window.event == SDL_WINDOWEVENT_EXPOSED ||
                        e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
                        expose = true;
                    }
                    break;
                default:
                    break;
                }
            } while (running && SDL_PollEvent(&e));
        }

        uint32_t frame = atomic_load_explicit(&shm->frame, memory_order_acquire);
        if (frame != shown) {
            shown = frame;
            compose();
            SDL_UpdateTexture(texture, NULL, framebuf, WIN_W * sizeof(uint32_t));
            expose = true;
        }
        if (expose) {
            expose = false;
            SDL_RenderClear(renderer);
            SDL_RenderCopy(renderer, texture, NULL, NULL);
            SDL_RenderPresent(renderer);
        }
    }

    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
