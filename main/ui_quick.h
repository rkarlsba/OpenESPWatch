/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Quick brightness: a panel from the top of the watch face (swipe down)
 * with a slider. Closes on a swipe up, a tap outside it or after a few
 * seconds untouched; the level is saved then. LVGL task only. */
void ui_quick_show(void);
void ui_quick_close(void);
bool ui_quick_is_open(void);

#ifdef __cplusplus
}
#endif
