/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Deep sleep at night (S3 board only; the C6 can't be woken by its IMU or
 * buttons from deep sleep). Between 22:00 and 07:00, when the watch is not
 * on USB, nothing is ringing or counting down, and it has lain still with
 * the screen dark for 30 minutes, it goes into deep sleep. Moving it
 * (the IMU's wake-on-motion line) or pressing BOOT wakes it, as does the
 * next alarm, a minute and a half early. It then starts up as after a
 * restart; the phone reconnects on its own. Setting kept in NVS, on by
 * default.
 */

/* First thing at boot: release the pins held through deep sleep. */
void night_sleep_boot(void);

/* Start checking (LVGL timer). After the UI is up. */
void night_sleep_start(void);

bool night_sleep_available(void);
bool night_sleep_enabled(void);
void night_sleep_set_enabled(bool on);

#ifdef __cplusplus
}
#endif
