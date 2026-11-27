/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

#define UI_SLIDE_MS 220

/* Slide obj in horizontally from from_x (e.g. -410 = from the left). */
void ui_slide_in(lv_obj_t *obj, int32_t from_x);

/* Slide obj out to to_x, then call done(obj) (hide or delete it). */
void ui_slide_out(lv_obj_t *obj, int32_t to_x, void (*done)(lv_obj_t *obj));

/* Common done callbacks. */
void ui_slide_done_hide(lv_obj_t *obj);
void ui_slide_done_delete(lv_obj_t *obj);

#ifdef __cplusplus
}
#endif
