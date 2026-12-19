/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  X6100 desktop simulator: the Aether X6100 Control library's own
 *  high-level control.c, compiled unchanged, except that its power-off
 *  call (kill(1, SIGUSR2), which tells the radio's init to shut down)
 *  closes the simulator instead of signalling the PC's init.
 */

#include <signal.h>
#include <sys/types.h>

int x6100_sim_kill(pid_t pid, int sig);
#define kill(pid, sig) x6100_sim_kill(pid, sig)

#include "control.c"
