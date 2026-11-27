/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Create the LVGL timer that shows incoming notifications. Call once with
 * the display lock held, after the rest of the UI. */
void notify_ui_init(void);

/* A notification from the phone: UTF-8 "app\tsender\ttext". Copies the
 * data, wakes the screen and shows it. Safe from any task. False if the
 * payload is malformed. */
bool notify_post(const char *data, size_t len);

#ifdef __cplusplus
}
#endif
