/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI
 *
 *  Speech shared by the digital-mode windows (Olivia, PSK31, JTTY, WSPR):
 *  where you are, the audio frequency as the knob moves it, and the end of
 *  a transmission. Received text is read by voice_decoder.h.
 *
 *  UI thread only.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* "20 meters, 14. 0 71": the window's name for the band ("20m") and the
 * dial frequency. `band` may be NULL. */
void digi_voice_where(char *out, size_t size, const char *band, int32_t dial_hz);

/* The window opened: "<name>. <where>. <extra>.", then its keys (Settings,
 * Speak function keys). One announcement, instead of a pop-up, a page name
 * and a window name racing each other. `extra` may be NULL. */
void digi_voice_open(const char *name, const char *band, int32_t dial_hz, const char *extra);

/* Another band or dial, once the key or knob stops. */
void digi_voice_band(const char *band, int32_t dial_hz);

/* The audio frequency the knob is on, once it stops: "1203 hertz". */
void digi_voice_offset(int hz);

/* Call when a transmission of the window's has ended. */
void digi_voice_tx_over(bool stopped);

/* A variant's name in words: "8/250" -> "8 tones, 250 hertz"; another form
 * is left as it is. */
void digi_voice_variant(const char *name, char *out, size_t size);

/* A report or level with its sign in words: -12 -> "minus 12". */
const char *digi_voice_signed(int v, char *out, size_t size);

/* A text too long for one announcement (a bulletin, a saved message), read
 * a part at a time as the knob is turned. The pager keeps its own copy. */
typedef struct {
    char  *text;
    size_t start, end; /* the part said last */
} digi_voice_pager_t;

/* A new text; NULL frees it. Says nothing. */
void digi_voice_pager_set(digi_voice_pager_t *p, const char *text);

/* Says the next part (dir 1), the one before (-1) or this one again (0),
 * after `before` (may be NULL). */
void digi_voice_pager_say(digi_voice_pager_t *p, int dir, const char *before);

#ifdef __cplusplus
}
#endif
