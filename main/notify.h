/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Create the new-messages badge on the watch face. Call once with the
 * display lock held, after the face and the app list. */
void notify_ui_init(void);

/* A notification from the phone: UTF-8 "app\tsender\ttext". Only counted
 * (the badge); the screen stays as it is. Safe from any task. False if the
 * payload is malformed. */
bool notify_post(const char *data, size_t len);

/* The messages panel has been opened: hide the badge. */
void notify_seen(void);

#ifdef __cplusplus
}
#endif
