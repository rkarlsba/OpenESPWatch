/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

#include <stdbool.h>

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Full-screen month calendar, opened by tapping the date on the face.
 * LVGL task only. */
void calendar_open(void);
void calendar_close(void);
bool calendar_is_open(void);

/* Swipes while open: left/right change month, down closes. Returns true
 * (consumed) while the calendar is open. */
bool calendar_gesture(lv_dir_t dir);

#ifdef __cplusplus
}
#endif
