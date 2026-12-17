/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

#include "lvgl.h"

/* Bring up LVGL, the AMOLED panel and touch; replaces bsp_display_start(),
 * whose S3 version registers the QSPI panel as an RGB panel. */
lv_display_t *display_start(void);

/* The touch input device, or NULL before display_start(). */
lv_indev_t *display_get_input_dev(void);
