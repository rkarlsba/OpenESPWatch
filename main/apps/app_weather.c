/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * Weather app: shows the forecast the phone app pushed (MET Norway / yr.no
 * data): now, the next hours and the next days. Scroll vertically, swipe
 * right to go back. Rebuilds itself when a new forecast arrives.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "units.h"
#include "ui_apps.h"
#include "ui_icons.h"
#include "watch_fonts.h"
#include "weather.h"

static lv_obj_t *s_root = NULL;
static lv_timer_t *s_timer = NULL;
static uint32_t s_gen;

/* Whole degrees in the chosen unit; units.c does the conversions. */
static int deg(int t10)
{
    return units_temp(t10);
}

static void precip(char *out, size_t len, int p10)
{
    units_precip(out, len, p10);
}

static void weekday(char *out, size_t len, time_t t)
{
    struct tm tm;
    localtime_r(&t, &tm);
    /* S_WEEKDAYS is "Sun,Mon,..." in the active language. */
    const char *days = tr(S_WEEKDAYS);
    for (int i = 0; i < tm.tm_wday && days; i++) {
        days = strchr(days, ',');
        if (days) days++;
    }
    if (!days) {
        snprintf(out, len, "%d", tm.tm_wday);
        return;
    }
    const char *end = strchr(days, ',');
    size_t n = end ? (size_t)(end - days) : strlen(days);
    snprintf(out, len, "%.*s", (int)n, days);
}

static lv_obj_t *label(lv_obj_t *parent, const lv_font_t *font, uint32_t color, const char *text)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_label_set_text(l, text);
    return l;
}

static lv_obj_t *row(lv_obj_t *parent)
{
    lv_obj_t *r = lv_obj_create(parent);
    lv_obj_remove_style_all(r);
    lv_obj_set_size(r, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(r, 12, 0);
    lv_obj_remove_flag(r, LV_OBJ_FLAG_CLICKABLE);
    return r;
}

static void build(void)
{
    lv_obj_clean(s_root);
    weather_t wx;
    weather_get(&wx);

    label(s_root, &watch_font_32, 0xFFFFFF, tr(S_APP_WEATHER));
    if (!wx.valid) {
        lv_obj_t *l = label(s_root, &watch_font_24, 0xB0B0C0, tr(S_WX_NO_DATA));
        lv_obj_set_width(l, LV_PCT(100));
        lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
        return;
    }

    char buf[64];
    if (wx.place[0]) {
        label(s_root, &watch_font_24, 0xB0B0C0, wx.place);
    }

    /* Now: big icon, temperature, wind and precipitation. */
    lv_obj_t *now = row(s_root);
    lv_obj_t *img = lv_image_create(now);
    lv_image_set_src(img, ui_icon_weather(wx.icon, true));
    lv_obj_t *col = lv_obj_create(now);
    lv_obj_remove_style_all(col);
    lv_obj_set_size(col, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
    snprintf(buf, sizeof(buf), "%d%s", deg(wx.temp10), units_temp_unit());
    label(col, &watch_font_32, 0xFFFFFF, buf);
    char pr[16];
    precip(pr, sizeof(pr), wx.precip10);
    char wind[16];
    units_wind(wind, sizeof(wind), wx.wind10);
    snprintf(buf, sizeof(buf), "%s · %s", wind, pr);
    label(col, &watch_font_20, 0xB0B0C0, buf);

    /* Next hours. */
    for (int i = 0; i < wx.nhours; i++) {
        const wx_hour_t *h = &wx.hours[i];
        struct tm tm;
        localtime_r(&h->t, &tm);
        lv_obj_t *r = row(s_root);
        snprintf(buf, sizeof(buf), "%02d", tm.tm_hour);
        lv_obj_t *l = label(r, &watch_font_24, 0xB0B0C0, buf);
        lv_obj_set_width(l, 40);
        lv_image_set_src(lv_image_create(r), ui_icon_weather(h->icon, false));
        snprintf(buf, sizeof(buf), "%d%s", deg(h->temp10), units_temp_unit());
        l = label(r, &watch_font_24, h->temp10 < 0 ? 0x80C8FF : 0xFF8A80, buf);
        lv_obj_set_width(l, 84);
        if (h->precip10 > 0) {
            precip(buf, sizeof(buf), h->precip10);
            label(r, &watch_font_20, 0x64B5F6, buf);
        }
    }

    /* Next days. */
    time_t today = time(NULL);
    struct tm tn;
    localtime_r(&today, &tn);
    for (int i = 0; i < wx.ndays; i++) {
        const wx_day_t *d = &wx.days[i];
        struct tm td;
        localtime_r(&d->t, &td);
        lv_obj_t *r = row(s_root);
        if (i == 0) {
            lv_obj_set_style_pad_top(r, 14, 0);
        }
        if (td.tm_yday == tn.tm_yday && td.tm_year == tn.tm_year) {
            strlcpy(buf, tr(S_WX_TODAY), sizeof(buf));
        } else {
            weekday(buf, sizeof(buf), d->t);
        }
        lv_obj_t *l = label(r, &watch_font_24, 0xFFFFFF, buf);
        lv_obj_set_width(l, 84);
        lv_image_set_src(lv_image_create(r), ui_icon_weather(d->icon, false));
        snprintf(buf, sizeof(buf), "%d°/%d%s", deg(d->max10), deg(d->min10), units_temp_unit());
        l = label(r, &watch_font_24, 0xFFFFFF, buf);
        lv_obj_set_width(l, 132);
        if (d->precip10 > 0) {
            precip(buf, sizeof(buf), d->precip10);
            label(r, &watch_font_20, 0x64B5F6, buf);
        }
    }

    struct tm tu;
    localtime_r(&wx.updated, &tu);
    snprintf(buf, sizeof(buf), "%02d.%02d %02d:%02d", tu.tm_mday, tu.tm_mon + 1, tu.tm_hour, tu.tm_min);
    char line[96];
    snprintf(line, sizeof(line), tr(S_WX_UPDATED), buf);
    lv_obj_t *u = label(s_root, &watch_font_20, 0x9090A0, line);
    lv_obj_set_style_pad_top(u, 14, 0);
    label(s_root, &watch_font_20, 0x9090A0, tr(S_WX_SOURCE));
}

static void tick(lv_timer_t *t)
{
    (void)t;
    uint32_t gen = weather_generation();
    if (gen != s_gen) {
        s_gen = gen;
        build();
    }
}

static void wx_open(lv_obj_t *root)
{
    s_root = root;
    lv_obj_add_flag(root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(root, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(root, LV_SCROLLBAR_MODE_ACTIVE);
    lv_obj_set_style_pad_hor(root, 24, 0);
    lv_obj_set_style_pad_ver(root, 18, 0);
    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(root, 8, 0);
    s_gen = weather_generation();
    build();
    s_timer = lv_timer_create(tick, 1000, NULL);
}

static void wx_close(void)
{
    if (s_timer) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
    s_root = NULL;
}

const watch_app_t app_weather = {
    .name = S_APP_WEATHER,
    .icon = ui_icon_app_weather,
    .open = wx_open,
    .close = wx_close,
};
