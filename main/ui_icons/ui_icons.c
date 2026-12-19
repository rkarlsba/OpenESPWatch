/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Image descriptors for the bitmaps from tools/gen_ui_icons.py, which live
 * in the storage partition (assets.c). Missing assets give NULL. */

#include "ui_icons.h"

#include <stdio.h>
#include <string.h>

#include "assets.h"
#include "ui_icons_assets.h"

typedef struct {
    char name[32];
    lv_image_dsc_t dsc;
    bool tried;
} slot_t;

/* Flags + app icons + weather icons in two sizes. */
static slot_t s_slots[80];

static const lv_image_dsc_t *argb(const char *name, int w, int h)
{
    slot_t *free_slot = NULL;
    for (size_t i = 0; i < sizeof(s_slots) / sizeof(s_slots[0]); i++) {
        if (s_slots[i].tried && strcmp(s_slots[i].name, name) == 0) {
            return s_slots[i].dsc.data ? &s_slots[i].dsc : NULL;
        }
        if (!s_slots[i].tried && !free_slot) {
            free_slot = &s_slots[i];
        }
    }
    if (!free_slot) {
        return NULL;
    }
    size_t size = 0;
    const uint8_t *data = assets_get(name, &size);
    strlcpy(free_slot->name, name, sizeof(free_slot->name));
    free_slot->tried = true;
    if (!data || size != (size_t)(w * h * 4)) {
        return NULL;
    }
    lv_image_dsc_t *d = &free_slot->dsc;
    d->header.magic = LV_IMAGE_HEADER_MAGIC;
    d->header.cf = LV_COLOR_FORMAT_ARGB8888;
    d->header.w = w;
    d->header.h = h;
    d->header.stride = w * 4;
    d->data_size = size;
    d->data = data;
    return d;
}

const lv_image_dsc_t *ui_icon_flag(const char *lang)
{
    char name[16];
    snprintf(name, sizeof(name), "flag_%s", lang ? lang : "");
    return argb(name, UI_FLAG_W, UI_FLAG_H);
}

const lv_image_dsc_t *ui_icon_app_debug(void)
{
    return argb("app_debug", UI_APP_ICON_SIZE, UI_APP_ICON_SIZE);
}

const lv_image_dsc_t *ui_icon_app_weather(void)
{
    return argb("app_weather", UI_APP_ICON_SIZE, UI_APP_ICON_SIZE);
}

const lv_image_dsc_t *ui_icon_app_snake(void)
{
    return argb("app_snake", UI_APP_ICON_SIZE, UI_APP_ICON_SIZE);
}

const lv_image_dsc_t *ui_icon_app_settings(void)
{
    return argb("app_settings", UI_APP_ICON_SIZE, UI_APP_ICON_SIZE);
}

const lv_image_dsc_t *ui_icon_app_messages(void)
{
    return argb("app_messages", UI_APP_ICON_SIZE, UI_APP_ICON_SIZE);
}

const lv_image_dsc_t *ui_icon_app_reader(void)
{
    return argb("app_reader", UI_APP_ICON_SIZE, UI_APP_ICON_SIZE);
}

const lv_image_dsc_t *ui_icon_app_stopwatch(void)
{
    return argb("app_stopwatch", UI_APP_ICON_SIZE, UI_APP_ICON_SIZE);
}

const lv_image_dsc_t *ui_icon_app_alarm(void)
{
    return argb("app_alarm", UI_APP_ICON_SIZE, UI_APP_ICON_SIZE);
}

const lv_image_dsc_t *ui_icon_app_steps(void)
{
    return argb("app_steps", UI_APP_ICON_SIZE, UI_APP_ICON_SIZE);
}

const lv_image_dsc_t *ui_icon_app_about(void)
{
    return argb("app_about", UI_APP_ICON_SIZE, UI_APP_ICON_SIZE);
}

const lv_image_dsc_t *ui_icon_weather(wx_icon_t icon, bool big)
{
    static const char *const cats[WX_ICON_COUNT] = {
        "clear_day", "clear_night", "partly_day", "partly_night", "cloudy",
        "fog", "rain", "sleet", "snow", "thunder",
    };
    if (icon < 0 || icon >= WX_ICON_COUNT) {
        icon = WX_CLOUDY;
    }
    char name[32];
    int size = big ? 96 : 40;
    snprintf(name, sizeof(name), "wx_%s_%d", cats[icon], size);
    return argb(name, size, size);
}
