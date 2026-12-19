/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

#include <stdbool.h>

#include "lvgl.h"
#include "weather.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Flag image for a language code, or NULL if there is none. */
const lv_image_dsc_t *ui_icon_flag(const char *lang);

/* Launcher icons (64x64). */
const lv_image_dsc_t *ui_icon_app_debug(void);
const lv_image_dsc_t *ui_icon_app_weather(void);
const lv_image_dsc_t *ui_icon_app_snake(void);
const lv_image_dsc_t *ui_icon_app_settings(void);
const lv_image_dsc_t *ui_icon_app_messages(void);
const lv_image_dsc_t *ui_icon_app_reader(void);
const lv_image_dsc_t *ui_icon_app_stopwatch(void);
const lv_image_dsc_t *ui_icon_app_alarm(void);
const lv_image_dsc_t *ui_icon_app_steps(void);
const lv_image_dsc_t *ui_icon_app_about(void);

/* Weather icon, 96x96 (big) or 40x40. */
const lv_image_dsc_t *ui_icon_weather(wx_icon_t icon, bool big);

#ifdef __cplusplus
}
#endif
