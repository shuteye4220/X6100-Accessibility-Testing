/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  X6100 desktop simulator: SDL window and the radio's controls.
 */

#pragma once

#include <stdbool.h>
#include "lvgl/lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The radio's input devices, as the GUI opens them. */
typedef enum {
    SIM_DEV_KEYPAD = 0,     /* /dev/input/event0: front and top buttons */
    SIM_DEV_KNOB_MAIN,      /* /dev/input/event1: main tuning knob */
    SIM_DEV_KNOB_VOL,       /* /dev/input/event2: VOL knob */
    SIM_DEV_KNOB_MFK,       /* /dev/input/event3: MFK knob */
    SIM_DEV_KEYPAD2,        /* /dev/input/event4 */
    SIM_DEV_KBD,            /* a USB keyboard: the PC's keyboard */
    SIM_DEV_COUNT
} sim_dev_t;

/* Checks it runs inside the x6100-sim sandbox, makes the input devices
 * and opens the window. False: print why and exit. */
bool sim_platform_init(void);

/* Path of one of the simulated input devices, for the GUI to open. */
char *sim_dev_path(sim_dev_t dev);

/* The display is lv_drivers/display/drm.h's API, implemented by the
 * simulator: drm_init(), drm_flip() (which also handles the window's
 * keyboard and mouse), drm_primary_begin/end_direct(), drm_get_sizes()
 * and drm_take_screenshot(). */

void sim_platform_shutdown(void);

#ifdef __cplusplus
}
#endif
