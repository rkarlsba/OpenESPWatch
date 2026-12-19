/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Deep sleep (S3 board only; the C6 can't be woken by its IMU or buttons
 * from deep sleep). At night (22:00–07:00 by default, adjustable) or at
 * any time, as chosen, when the watch is not on USB, nothing is ringing or
 * counting down, and it has lain still with the screen dark for 10
 * minutes, it goes into deep sleep. Moving it (the IMU's wake-on-motion
 * line) or pressing BOOT wakes it, as does the next alarm, a minute and a
 * half early. It then starts up as after a restart (about 1.2 s); the
 * phone reconnects on its own, and messages sent meanwhile are missed.
 * Settings kept in NVS; night only by default.
 */

typedef enum {
    DEEP_SLEEP_OFF = 0,
    DEEP_SLEEP_NIGHT,
    DEEP_SLEEP_ALWAYS,
    DEEP_SLEEP_MODE_COUNT
} deep_sleep_mode_t;

/* First thing at boot: release the pins held through deep sleep. */
void night_sleep_boot(void);

/* Start checking (LVGL timer). After the UI is up. */
void night_sleep_start(void);

bool night_sleep_available(void);
deep_sleep_mode_t night_sleep_mode(void);
void night_sleep_set_mode(deep_sleep_mode_t mode);

/* The night, in whole hours: from `from`:00 to `to`:00 (wraps midnight
 * when from > to; from == to is the whole day). */
void night_sleep_window(int *from, int *to);
void night_sleep_set_window(int from, int to);

#ifdef __cplusplus
}
#endif
