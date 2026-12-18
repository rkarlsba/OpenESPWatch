/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

#include <stdbool.h>

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Popup list used for every setting with more than two options. Tap an
 * option to pick it, tap outside the list to cancel. label(i) returns the
 * text of option i; icon(i) may be NULL. Call with the display lock held. */
void ui_chooser_show(const char *title, int count, const char *(*label)(int),
                     const void *(*icon)(int), int current, void (*on_pick)(int idx));

/* Optional, right after ui_chooser_show(): pressing and holding option idx
 * closes the chooser and calls on_hold(idx) instead of on_pick. */
void ui_chooser_on_hold(void (*on_hold)(int idx));

void ui_chooser_close(void);
bool ui_chooser_is_open(void);

#ifdef __cplusplus
}
#endif
