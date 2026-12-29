/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  X6100 simulator: what the stock firmware needs from a PC in place of
 *  the radio's hardware. Built for ARM and loaded into the GUI of an
 *  unmodified SD card image (LD_PRELOAD), so its functions take the place
 *  of the image's own:
 *
 *   - the display (drm.h of lv_drivers): the two planes the GUI draws are
 *     kept in a shared memory file the PC's viewer window shows;
 *   - the ALSA mixer: the radio's codec controls, which a PC doesn't have
 *     (without them the GUI stops on an assertion);
 *   - readdir() for 32-bit programs: see readdir32.c.
 *
 *  Nothing else of the image is changed.
 */

#define _GNU_SOURCE

#include "lv_drivers/display/drm.h"
#include "sim_display.h"

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/* LVGL's, from the GUI's own liblvgl. Weak: the library is preloaded into
 * every program the GUI starts (shell commands too), most without LVGL;
 * only the GUI ever calls drm_init(). */
#pragma weak lv_disp_drv_init
#pragma weak lv_disp_draw_buf_init
#pragma weak lv_disp_flush_ready

#define PANEL_W SIM_PANEL_W
#define PANEL_H SIM_PANEL_H

static void fatal(const char *what) {
    fprintf(stderr, "x6100-sim: %s\n", what);
    _exit(1);
}

/* ------------------------------------------------------------------ */
/* Display                                                            */
/* ------------------------------------------------------------------ */

static sim_display_t     *shm;
static uint32_t          *direct_buf;
static lv_disp_draw_buf_t draw_buf_primary;
static lv_disp_draw_buf_t draw_buf_overlay;
static bool               dirty;
static struct timespec    last_flip;

static void map_display(void) {
    const char *path = getenv("X6100_SIM_DISPLAY");
    if (!path || path[0] != '/') path = SIM_DISPLAY_PATH;

    /* Made by the viewer, which is already showing it. */
    int fd = open(path, O_RDWR | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0) fatal("no display: start the simulator with the x6100-sim launcher");

    struct stat st;
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || (size_t)st.st_size != sizeof(sim_display_t)) {
        fatal("the display file isn't the simulator's");
    }
    shm = mmap(NULL, sizeof(sim_display_t), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (shm == MAP_FAILED) fatal("can't map the display");
    if (shm->magic != SIM_DISPLAY_MAGIC || shm->version != SIM_DISPLAY_VERSION) {
        fatal("the viewer and the simulator libraries are from different versions");
    }

    direct_buf = calloc(PANEL_W * PANEL_H, sizeof(uint32_t));
    if (!direct_buf) fatal("out of memory");
}

static void plane_write(uint32_t *plane, const lv_area_t *area, const uint32_t *src) {
    int32_t w  = area->x2 - area->x1 + 1;
    int32_t x1 = LV_MAX(area->x1, 0);
    int32_t y1 = LV_MAX(area->y1, 0);
    int32_t x2 = LV_MIN(area->x2, PANEL_W - 1);
    int32_t y2 = LV_MIN(area->y2, PANEL_H - 1);

    if (x1 > x2 || y1 > y2) return;

    for (int32_t y = y1; y <= y2; y++) {
        memcpy(&plane[y * PANEL_W + x1], src + (y - area->y1) * w + (x1 - area->x1),
               (size_t)(x2 - x1 + 1) * sizeof(uint32_t));
    }
    dirty = true;
}

static void flush_primary(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color_p) {
    plane_write(shm->primary, area, (const uint32_t *)color_p);
    lv_disp_flush_ready(drv);
}

static void flush_overlay(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color_p) {
    plane_write(shm->overlay, area, (const uint32_t *)color_p);
    lv_disp_flush_ready(drv);
}

static void init_drv(lv_disp_drv_t *drv, lv_disp_draw_buf_t *db,
                     void (*flush)(lv_disp_drv_t *, const lv_area_t *, lv_color_t *)) {
    size_t      px = PANEL_W * PANEL_H;
    lv_color_t *b  = calloc(px, sizeof(lv_color_t));

    if (!b) fatal("out of memory");
    lv_disp_draw_buf_init(db, b, NULL, px);
    lv_disp_drv_init(drv);
    drv->draw_buf = db;
    drv->hor_res  = PANEL_W;
    drv->ver_res  = PANEL_H;
    drv->flush_cb = flush;
}

void drm_init(lv_disp_drv_t *disp_drv_primary, lv_disp_drv_t *disp_drv_overlay) {
    if (!lv_disp_drv_init || !lv_disp_draw_buf_init || !lv_disp_flush_ready) fatal("drm_init() without LVGL");
    if (!shm) map_display();
    init_drv(disp_drv_primary, &draw_buf_primary, flush_primary);
    init_drv(disp_drv_overlay, &draw_buf_overlay, flush_overlay);
}

void drm_get_sizes(lv_coord_t *width, lv_coord_t *height, uint32_t *dpi) {
    if (width) *width = PANEL_W;
    if (height) *height = PANEL_H;
    if (dpi) *dpi = 233; /* 4" 800 x 480 */
}

bool drm_primary_begin_direct(drm_direct_ctx_t *ctx, uint32_t pixels_needed) {
    if (!shm || pixels_needed > PANEL_W * PANEL_H) return false;
    ctx->buf        = (lv_color_t *)direct_buf;
    ctx->max_pixels = PANEL_W * PANEL_H;
    return true;
}

void drm_primary_end_direct(const lv_area_t *area) {
    plane_write(shm->primary, area, direct_buf);
}

/* The radio's drm_flip() waits for the last page flip (the panel's 60 Hz)
 * before showing what's new; so this, which also keeps an emulated GUI from
 * drawing more often than anyone sees. Nothing new: back at once, as there. */
void drm_flip(void) {
    if (!shm || !dirty) return;

    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    long ms = (now.tv_sec - last_flip.tv_sec) * 1000L + (now.tv_nsec - last_flip.tv_nsec) / 1000000L;
    if (ms >= 0 && ms < 16) {
        struct timespec ts = {0, (16 - ms) * 1000000L};
        nanosleep(&ts, NULL);
        clock_gettime(CLOCK_MONOTONIC, &now);
    }
    last_flip = now;
    dirty     = false;
    atomic_fetch_add_explicit(&shm->frame, 1, memory_order_release);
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

/* As drm.c: the two planes blended, in panel orientation. */
void drm_take_screenshot(uint8_t *buf) {
    uint32_t *out = (uint32_t *)buf;
    if (!shm) return;
    for (size_t i = 0; i < PANEL_W * PANEL_H; i++) {
        out[i] = blend(shm->primary[i], shm->overlay[i]);
    }
}

void drm_exit(void) {
}

/* ------------------------------------------------------------------ */
/* ALSA mixer                                                         */
/* ------------------------------------------------------------------ */

/* The GUI sets the codec's levels (in dB) and reads them back; here they
 * are only remembered. The receiver's volume is the BASE's, simulated in
 * the control library. */

#define MIXER_ELEMS 24

typedef struct {
    char     name[64];
    unsigned index;
} sim_selem_id_t;

typedef struct {
    bool     used;
    char     name[64];
    unsigned index;
    long     playback_db;
    long     capture_db;
} sim_elem_t;

static sim_elem_t      mixer_elems[MIXER_ELEMS];
static pthread_mutex_t mixer_lock = PTHREAD_MUTEX_INITIALIZER;
static char            mixer_handle; /* any non-NULL handle */

int snd_mixer_open(void **mixer, int mode) {
    (void)mode;
    *mixer = &mixer_handle;
    return 0;
}

int snd_mixer_close(void *mixer) {
    (void)mixer;
    return 0;
}

int snd_mixer_attach(void *mixer, const char *name) {
    (void)mixer;
    (void)name;
    return 0;
}

int snd_mixer_selem_register(void *mixer, void *options, void **classp) {
    (void)mixer;
    (void)options;
    if (classp) *classp = NULL;
    return 0;
}

int snd_mixer_load(void *mixer) {
    (void)mixer;
    return 0;
}

size_t snd_mixer_selem_id_sizeof(void) {
    return sizeof(sim_selem_id_t);
}

void snd_mixer_selem_id_set_name(void *obj, const char *val) {
    sim_selem_id_t *id = obj;
    snprintf(id->name, sizeof(id->name), "%s", val ? val : "");
}

void snd_mixer_selem_id_set_index(void *obj, unsigned int val) {
    ((sim_selem_id_t *)obj)->index = val;
}

void *snd_mixer_find_selem(void *mixer, const void *obj) {
    const sim_selem_id_t *id   = obj;
    sim_elem_t           *free_e = NULL;
    sim_elem_t           *found  = NULL;

    (void)mixer;
    pthread_mutex_lock(&mixer_lock);
    for (int i = 0; i < MIXER_ELEMS; i++) {
        sim_elem_t *e = &mixer_elems[i];
        if (!e->used) {
            if (!free_e) free_e = e;
        } else if (e->index == id->index && strcmp(e->name, id->name) == 0) {
            found = e;
            break;
        }
    }
    if (!found && free_e) {
        free_e->used  = true;
        free_e->index = id->index;
        snprintf(free_e->name, sizeof(free_e->name), "%s", id->name);
        found = free_e;
    }
    pthread_mutex_unlock(&mixer_lock);
    return found;
}

int snd_mixer_selem_set_playback_dB_all(void *elem, long value, int dir) {
    (void)dir;
    if (!elem) return -EINVAL;
    ((sim_elem_t *)elem)->playback_db = value;
    return 0;
}

int snd_mixer_selem_set_capture_dB_all(void *elem, long value, int dir) {
    (void)dir;
    if (!elem) return -EINVAL;
    ((sim_elem_t *)elem)->capture_db = value;
    return 0;
}

int snd_mixer_selem_get_playback_dB(void *elem, int channel, long *value) {
    (void)channel;
    if (!elem || !value) return -EINVAL;
    *value = ((sim_elem_t *)elem)->playback_db;
    return 0;
}

int snd_mixer_selem_get_capture_dB(void *elem, int channel, long *value) {
    (void)channel;
    if (!elem || !value) return -EINVAL;
    *value = ((sim_elem_t *)elem)->capture_db;
    return 0;
}
