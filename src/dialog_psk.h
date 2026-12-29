/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *  Copyright (c) 2026 Kris SP2KMO
 *  Part of OpenX6100 (github.com/OpenX6100)
 *
 *  Xiegu X6100 LVGL GUI - PSK31 window
 */

#pragma once

#include "dialog.h"

extern dialog_t *dialog_psk;

/* "Speak here": the band, where the decoder is and how well it hears. */
void dialog_psk_say_status(void);

/* "Speak signals": the signals in the window's own waterfall (the main
 * spectrum is off while it is open), to turn the main knob to. */
void dialog_psk_say_signals(void);
