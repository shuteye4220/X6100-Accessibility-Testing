/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI
 *
 *  Speech shared by the digital-mode windows. See digi_voice.h.
 */

#include "digi_voice.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "buttons.h"
#include "voice.h"
#include "voice_text.h"

void digi_voice_where(char *out, size_t size, const char *band, int32_t dial_hz) {
    char f[48], b[48] = "";

    voice_text_freq(dial_hz, f, sizeof(f));
    if (band && *band) {
        voice_text_band(band, 0, b, sizeof(b));
    }
    snprintf(out, size, "%s%s%s", b, b[0] ? ", " : "", f);
}

void digi_voice_open(const char *name, const char *band, int32_t dial_hz, const char *extra) {
    char where[112], text[320];

    digi_voice_where(where, sizeof(where), band, dial_hz);
    snprintf(text, sizeof(text), "%s. %s%s%s", name, where, extra && *extra ? ". " : "", extra ? extra : "");
    voice_silence(); /* the key page it loaded may have begun */
    buttons_say_window(text);
}

void digi_voice_band(const char *band, int32_t dial_hz) {
    char where[112];

    digi_voice_where(where, sizeof(where), band, dial_hz);
    voice_delay_say_text_fmt("%s", where);
}

void digi_voice_offset(int hz) {
    voice_delay_say_text_fmt("%d hertz", hz);
}

void digi_voice_tx_over(bool stopped) {
    voice_say_text_fmt(stopped ? "Transmission stopped" : "Sent");
}

void digi_voice_variant(const char *name, char *out, size_t size) {
    int tones, bw;

    if (name && sscanf(name, "%d/%d", &tones, &bw) == 2) {
        snprintf(out, size, "%d tones, %d hertz", tones, bw);
    } else {
        snprintf(out, size, "%s", name ? name : "");
    }
}

const char *digi_voice_signed(int v, char *out, size_t size) {
    snprintf(out, size, "%s%d", v < 0 ? "minus " : "", abs(v));
    return out;
}

#define PART_CHARS 220 /* about 15 seconds of speech */

void digi_voice_pager_set(digi_voice_pager_t *p, const char *text) {
    free(p->text);
    p->text  = text ? strdup(text) : NULL;
    p->start = p->end = 0;
}

void digi_voice_pager_say(digi_voice_pager_t *p, int dir, const char *before) {
    char   part[PART_CHARS + 1];
    size_t n;

    /* The knob asks for another part: the one being said gives way, or this
     * one would be dropped and the reader would move on without it. */
    voice_silence();

    if (!p->text || !p->text[0]) {
        voice_say_text_fmt("%s%sNo text", before ? before : "", before && *before ? ". " : "");
        return;
    }
    if (dir > 0 && p->end > 0 && !p->text[p->end]) {
        voice_say_text_fmt("End of the text");
        return;
    }
    if (dir < 0 && p->start == 0) {
        voice_say_text_fmt("Start of the text");
        return;
    }
    if (dir > 0) {
        p->start = p->end;
    } else if (dir < 0) {
        /* parts are cut from the start on: find the one that ends here */
        size_t from = 0;

        for (size_t e = voice_text_part_end(p->text, 0, PART_CHARS); e < p->start; e = voice_text_part_end(p->text, from, PART_CHARS)) {
            from = e;
        }
        p->start = from;
    }
    p->end = voice_text_part_end(p->text, p->start, PART_CHARS);

    n = p->end - p->start;
    if (n >= sizeof(part)) {
        n = sizeof(part) - 1;
    }
    memcpy(part, p->text + p->start, n);
    part[n] = '\0';
    for (char *c = part; *c; c++) {
        if (*c == '\n' || *c == '\t' || *c == '*') { /* '*': a lost character */
            *c = ' ';
        }
    }
    voice_say_text_fmt("%s%s%s", before ? before : "", before && *before ? ". " : "", part);
}
