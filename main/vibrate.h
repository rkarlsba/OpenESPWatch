/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Vibration motor (S3 board, if fitted). No-ops on a board without one,
 * or when turned off in Settings (kept in NVS). Any task. */
bool vibrate_available(void);
bool vibrate_enabled(void);
void vibrate_set_enabled(bool on);

void vibrate_short(void);        /* one buzz: a message */
void vibrate_ring_start(void);   /* buzz-buzz … pause, until stopped: alarm, timer */
void vibrate_stop(void);

#ifdef __cplusplus
}
#endif
