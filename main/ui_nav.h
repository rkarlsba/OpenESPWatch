/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Set up swipe navigation (face <-> app list <-> apps), the swipe-vs-tap
 * filter and the BOOT/PWR buttons. Call once with the display lock held,
 * after the watch face and app list exist. */
void ui_nav_create(void);

#ifdef __cplusplus
}
#endif
