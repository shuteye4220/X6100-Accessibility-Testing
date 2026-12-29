/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  X6100 simulator: the BASE's audio out to the (simulated) codec.
 */

#pragma once

#include <stdbool.h>

/* Starts the thread taking the simulated BASE's audio to the sound server.
 * Called from x6100_control_init(); again does nothing. */
bool sim_audio_start(void);
