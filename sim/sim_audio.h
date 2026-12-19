/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  X6100 desktop simulator: the receiver audio path (sim_audio.c).
 */

#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Speaker audio to the PC's default output, receiver audio to the GUI. */
bool sim_audio_start(void);
void sim_audio_stop(void);

#ifdef __cplusplus
}
#endif
