/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Create the face selected in settings on the active screen and keep it
 * updated. Call once, with the display lock held, after settings_init(). */
void watch_face_create(void);

/* Registered faces; index 0 is the default. */
int watch_face_count(void);
const char *watch_face_id(int idx);
const char *watch_face_name(int idx);  /* translated */
int watch_face_find(const char *id);   /* -1 if unknown */

/* Bring the face up to the current time now (before a wake's first frame). */
void watch_face_refresh(void);

#ifdef __cplusplus
}
#endif
