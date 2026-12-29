/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  X6100 desktop simulator: what the simulated BASE offers beyond the
 *  Aether control library's own API.
 */

#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Receiver audio, as the BASE sends it to the radio's codec. */
#define X6100_SIM_AUDIO_RATE    48000

/*
 * Called from the radio thread with each flow packet's worth of audio
 * (35 ms), 16-bit mono at X6100_SIM_AUDIO_RATE:
 *   rx       the demodulated receiver audio before the volume control,
 *            which the GUI's decoders and recorder take (on the radio,
 *            its capture device);
 *   speaker  what the radio's speaker plays: rx at the VOL setting, or
 *            the CW sidetone while transmitting.
 * The callback must not block: copy the samples and return.
 */
typedef void (*x6100_sim_audio_cb_t)(const int16_t *rx, const int16_t *speaker, size_t n, void *user);

/* Set once, before the radio thread starts (base_audio.c, from
 * x6100_control_init()). */
void x6100_sim_audio_subscribe(x6100_sim_audio_cb_t cb, void *user);

#ifdef __cplusplus
}
#endif
