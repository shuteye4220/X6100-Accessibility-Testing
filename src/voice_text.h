/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI
 *
 *  Turning radio values into text that reads well through the speech
 *  synthesizer. Pure functions, unit tested on the host
 *  (tests/test_voice_text.cpp).
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
#include <string>
#include <vector>

namespace voice {

/* A frequency as "MHz.|kHz": 14 200 050 Hz -> "14.|200 point 0 5". The '|'
 * marks where the MHz prompt ends. Leading zeros of the kHz part are spoken,
 * so 14 005 kHz is not heard as 14.5 MHz. Below 1 MHz: "810 kilohertz". */
std::string freq_text(int32_t freq_hz);

/* "40m CW" -> "40 meters CW", "70cm" -> "70 centimeters"; a negative band
 * id (a gap between bands) is "out of band". */
std::string band_text(const std::string &name, int32_t band_id);

/* An on-screen label made speakable ("Filter BW:\n2700 Hz" -> "Filter
 * bandwidth, 2700 hertz", "(VOL 1:2)" -> "volume 1 of 2"). */
std::string label_text(const std::string &label);

/* dBm as S units: "S 7", "S 9 plus 20 decibels". */
std::string s_meter_text(float dbm);

/* At most `decimals` digits after the point, trailing zeros dropped. */
std::string number_text(float value, int decimals);

/* Decoded RTTY/CW/digital text made speakable: callsigns and other
 * letter-digit mixes, and ham abbreviations, are spelled out ("CQ DE
 * VE3XYZ K" -> "C Q D E V E 3 X Y Z K"); control characters go; runs of
 * spaces and line breaks become one pause. Plain words and numbers are
 * left for the synthesizer. */
std::string decoded_text(const std::string &text);

/* A Maidenhead locator in ITU phonetics: "FN25dk" -> "Foxtrot November
 * 2 5 Delta Kilo". */
std::string grid_text(const std::string &grid);

/* Degrees as degrees and tenths of minutes: 45.4215, latitude ->
 * "45 degrees 25 point 3 minutes north". */
std::string coord_text(double deg, bool latitude);

/* Memory use, in kilobytes as /proc/meminfo has it. zram_* (compressed swap
 * in RAM): what is stored there, and the memory that takes; 0 without it. */
struct MemoryInfo {
    long total_kb;
    long available_kb;
    long self_kb; /* this program (VmRSS) */
    long swap_total_kb;
    long swap_free_kb;
    long zram_stored_kb;
    long zram_used_kb;
};

/* A field of /proc/meminfo or /proc/<pid>/status ("MemAvailable"), in kB;
 * -1 if it isn't there. */
long meminfo_kb(const std::string &text, const char *key);

/* "Memory, 312 megabytes free of 494. This program uses 85. Swap, 20
 * megabytes used of 247, compressed into 7." */
std::string memory_text(const MemoryInfo &m);

/* Signals in a spectrum (Speak signals). */
struct SignalPeak {
    int   bin;
    float above_db; /* above the noise floor */
};

/* The peaks of `v` (dB, n bins) standing at least `above_db` over the noise
 * floor (the median), strongest first, at most `max`, none within
 * `min_sep` bins of a stronger one. The first and last two bins are left
 * out (edges), and so are `skip_from`..`skip_to` (-1: none). `*total`: how
 * many there were before `max` cut the list. */
std::vector<SignalPeak> find_peaks(const float *v, int n, float above_db, int min_sep, int max, int *total,
                                   int skip_from = -1, int skip_to = -1);

struct Signal {
    int32_t freq_hz;
    float   above_db;
};

/* "3 strongest of 7 signals. 14. 0 76, 1.2 kilohertz above, 22 decibels over
 * the noise. ..." Offsets from `dial_hz`: "on frequency" within 150 Hz.
 * With none: "No signals over the noise, within 50 kilohertz either side."
 * (`span_hz` is the whole spectrum's width.) */
std::string signals_text(const std::vector<Signal> &signals, int total, int32_t dial_hz, int32_t span_hz);

} // namespace voice

extern "C" {
#endif

/* C versions, writing into `out` (always terminated). voice_text_freq
 * returns the length of the MHz prompt ("14. ") within `out`, for
 * voice.cpp's repeat throttle; 0 if there is none. */
size_t voice_text_freq(int32_t freq_hz, char *out, size_t n);
void   voice_text_band(const char *name, int32_t band_id, char *out, size_t n);
void   voice_text_label(const char *label, char *out, size_t n);
void   voice_text_s_meter(float dbm, char *out, size_t n);
void   voice_text_number(float value, int decimals, char *out, size_t n);
void   voice_text_grid(const char *grid, char *out, size_t n);
void   voice_text_coord(double deg, bool latitude, char *out, size_t n);
void   voice_text_decoded(const char *text, char *out, size_t n);
/* Numbers of 7 digits or more (a ship's MMSI, '?' for a digit that was
 * lost) digit by digit, not as "two hundred and forty seven million". */
void   voice_text_spaced(const char *text, char *out, size_t n);

/* Where a part of at most `max` characters of `text` that starts at `from`
 * ends, to read a long text a part at a time: at a sentence or line end if
 * there is one in its second half, else between words. */
size_t voice_text_part_end(const char *text, size_t from, size_t max);

#ifdef __cplusplus
}
#endif
