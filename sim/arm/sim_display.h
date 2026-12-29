/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  X6100 simulator: the shared display between the GUI (ARM, in the
 *  image) and the viewer window (the PC's own program).
 *
 *  A file of fixed size the viewer creates: this header, then the two
 *  planes the GUI draws, in the radio's panel orientation (480 x 800,
 *  ARGB8888): the primary plane (spectrum, waterfall) and the overlay
 *  plane over it, with alpha. After drawing, the GUI adds 1 to `frame`.
 *  The same layout on both sides: only fixed-size fields.
 */

#pragma once

#include <stdint.h>

#define SIM_DISPLAY_PATH    "/dev/shm/x6100-sim-display"
#define SIM_DISPLAY_MAGIC   0x53313658u /* "X61S" */
#define SIM_DISPLAY_VERSION 1u

#define SIM_PANEL_W 480
#define SIM_PANEL_H 800

typedef struct {
    uint32_t          magic;
    uint32_t          version;
    uint32_t          width;
    uint32_t          height;
    _Atomic uint32_t  frame;
    uint32_t          reserved[11]; /* 64 bytes */
    uint32_t          primary[SIM_PANEL_W * SIM_PANEL_H];
    uint32_t          overlay[SIM_PANEL_W * SIM_PANEL_H];
} sim_display_t;

_Static_assert(sizeof(_Atomic uint32_t) == 4, "frame counter is 32 bits");
_Static_assert(__builtin_offsetof(sim_display_t, primary) == 64, "header is 64 bytes");
