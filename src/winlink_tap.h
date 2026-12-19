/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI
 *
 *  Between the Winlink modem and its client (dialog_winlink.c): the
 *  client (Pat, or a program on the network) connects here, on the
 *  modem's usual ports, and everything is passed on to the modem, which
 *  listens on the radio only. The command lines both ways are copied
 *  for the window, so it can show and say what the modem is doing -
 *  connected, disconnected, busy, speed - whichever modem it is: xara and
 *  Mercury speak VARA's host protocol, ardopcf ARDOP's.
 *
 *  Two ports, as the modems have: commands on the given one, data on the
 *  next. One client at a time, as the modems take. Its own thread; the
 *  lines are taken by the UI thread with winlink_tap_line().
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Starts listening on addr:port and addr:port+1 ("127.0.0.1" for the radio
 * only, "0.0.0.0" for every network), passing connections on to the
 * modem at 127.0.0.1:modem_port and modem_port+1. False (and why, in
 * errno) if the ports can't be had. */
bool winlink_tap_start(const char *addr, int port, int modem_port);

/* Hangs up and stops. Safe to call when not started. */
void winlink_tap_stop(void);

/* The next command line seen, oldest first, without its "\r": from the
 * modem to its client, or the other way. False if none waiting. */
bool winlink_tap_line(char *out, size_t n, bool *from_modem);

#ifdef __cplusplus
}
#endif
