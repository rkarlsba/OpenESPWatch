/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * Weather app: shows the forecast the phone app pushed (MET Norway / yr.no
 * data): now, the next hours and the next days. Scroll vertically, swipe
 * right to go back. Rebuilds itself when a new forecast arrives.
 *
 * Long press: pick a recent place or the phone's position, or type to
 * search (yr.no's place search, through the phone app when it is
 * connected, else over Wi-Fi) and fix the forecast to a place.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "i18n.h"
#include "units.h"
#include "ui_apps.h"
#include "ui_icons.h"
#include "watch_fonts.h"
#include "weather.h"
#include "wx_fetch.h"

static lv_obj_t *s_root = NULL;
static lv_timer_t *s_timer = NULL;
static uint32_t s_gen;

/* Place search overlay. */
static lv_obj_t *s_search, *s_search_status, *s_search_ta;
static lv_timer_t *s_search_timer;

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
        label(s_root, &watch_font_20, 0x9090A0, tr(S_WX_HOLD_PLACE));
        return;
    }

    char buf[64];
    char fixed[40];
    if (weather_fixed_place(fixed, sizeof(fixed), NULL, NULL) && strcmp(fixed, wx.place) != 0) {
        /* Just picked: the old forecast is for somewhere else. */
        label(s_root, &watch_font_24, 0xB0B0C0, fixed);
        label(s_root, &watch_font_20, 0x9090A0, tr(S_WX_FETCHING));
        label(s_root, &watch_font_20, 0x9090A0, tr(S_WX_HOLD_PLACE));
        return;
    }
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
    label(s_root, &watch_font_20, 0x9090A0, tr(S_WX_HOLD_PLACE));
}

/* ---------- Place search ---------- */

/* Rows under the search field: the phone's position and recent places
 * while the field is empty, search results (refreshed as you type) after. */
#define MAX_ROWS (WX_SEARCH_MAX > WEATHER_RECENT_MAX ? WX_SEARCH_MAX : WEATHER_RECENT_MAX)
#define TYPE_DELAY_MS 600

static lv_obj_t *s_search_list;
static lv_timer_t *s_type_timer;
static wx_place_t s_rows[MAX_ROWS];

static void search_close(void)
{
    if (s_search_timer) {
        lv_timer_delete(s_search_timer);
        s_search_timer = NULL;
    }
    if (s_type_timer) {
        lv_timer_delete(s_type_timer);
        s_type_timer = NULL;
    }
    if (s_search) {
        lv_obj_delete(s_search);
        s_search = NULL;
    }
}

static void pick_place_cb(lv_event_t *e)
{
    const wx_place_t *p = &s_rows[(intptr_t)lv_event_get_user_data(e)];
    weather_recent_add(p);
    weather_set_place(p->name, p->lat, p->lon);
    wx_fetch_now();
    search_close();
}

static void pick_phone_cb(lv_event_t *e)
{
    (void)e;
    weather_set_place(NULL, 0, 0);
    wx_fetch_now();
    search_close();
}

static lv_obj_t *add_row(const char *icon, const char *name, const char *region)
{
    char text[96];
    snprintf(text, sizeof(text), "%s%s%s", name, region && region[0] ? " · " : "", region ? region : "");
    lv_obj_t *btn = lv_list_add_button(s_search_list, icon, text);
    lv_obj_set_style_bg_color(btn, lv_color_hex(0x1C1C22), 0);
    lv_obj_set_style_text_color(btn, lv_color_white(), 0);
    lv_obj_set_style_pad_ver(btn, 10, 0);
    lv_obj_t *lbl = lv_obj_get_child(btn, -1);
    lv_label_set_long_mode(lbl, LV_LABEL_LONG_MODE_DOTS);
    return btn;
}

static void set_status(const char *text)
{
    lv_label_set_text(s_search_status, text);
    if (text[0]) {
        lv_obj_remove_flag(s_search_status, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(s_search_status, LV_OBJ_FLAG_HIDDEN);
    }
}

/* Empty field: the phone's position first, then recent places. */
static void show_recent(void)
{
    lv_obj_clean(s_search_list);
    set_status("");
    char phone[40];
    bool known = weather_phone_location(NULL, NULL, phone, sizeof(phone));
    lv_obj_t *b = add_row(LV_SYMBOL_GPS, tr(S_WX_USE_PHONE), known ? phone : NULL);
    lv_obj_add_event_cb(b, pick_phone_cb, LV_EVENT_CLICKED, NULL);
    int n = weather_recent(s_rows, WEATHER_RECENT_MAX);
    for (int i = 0; i < n; i++) {
        b = add_row(LV_SYMBOL_LOOP, s_rows[i].name, s_rows[i].region);
        lv_obj_add_event_cb(b, pick_place_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }
}

static void search_poll_cb(lv_timer_t *t)
{
    (void)t;
    int n = 0;
    wx_search_state_t st = wx_search_result(s_rows, WX_SEARCH_MAX, &n);
    if (st == WX_SEARCH_BUSY) {
        return;
    }
    lv_timer_delete(s_search_timer);
    s_search_timer = NULL;
    lv_obj_clean(s_search_list);
    if (st == WX_SEARCH_NO_WIFI) {
        set_status(tr(S_WX_NEED_WIFI));
    } else if (st != WX_SEARCH_DONE) {
        set_status(tr(S_WX_SEARCH_FAILED));
    } else if (n == 0) {
        set_status(tr(S_WX_NO_PLACES));
    } else {
        set_status("");
        for (int i = 0; i < n; i++) {
            lv_obj_t *b = add_row(NULL, s_rows[i].name, s_rows[i].region);
            lv_obj_add_event_cb(b, pick_place_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        }
    }
}

static void run_search(void)
{
    const char *q = lv_textarea_get_text(s_search_ta);
    if (strlen(q) < 2) {
        show_recent();
        return;
    }
    set_status(tr(S_WX_SEARCHING));
    wx_search_start(q);
    if (!s_search_timer) {
        s_search_timer = lv_timer_create(search_poll_cb, 250, NULL);
    }
}

static void type_timer_cb(lv_timer_t *t)
{
    (void)t;
    lv_timer_delete(s_type_timer);
    s_type_timer = NULL;
    run_search();
}

/* Search as you type, once typing pauses. */
static void ta_changed_cb(lv_event_t *e)
{
    (void)e;
    if (s_type_timer) {
        lv_timer_reset(s_type_timer);
    } else {
        s_type_timer = lv_timer_create(type_timer_cb, TYPE_DELAY_MS, NULL);
    }
}

static void search_kb_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) == LV_EVENT_CANCEL) {
        search_close();
        return;
    }
    if (s_type_timer) {
        lv_timer_delete(s_type_timer);
        s_type_timer = NULL;
    }
    run_search();
}

static void search_open(void)
{
    if (s_search) {
        return;
    }
    s_search = lv_obj_create(lv_screen_active());
    lv_obj_set_size(s_search, LV_PCT(100), LV_PCT(100));
    lv_obj_center(s_search);
    lv_obj_set_style_bg_color(s_search, lv_color_black(), 0);
    lv_obj_set_style_border_width(s_search, 0, 0);
    lv_obj_set_style_radius(s_search, 0, 0);
    lv_obj_set_style_pad_hor(s_search, 14, 0);
    lv_obj_set_style_pad_top(s_search, 16, 0);
    lv_obj_set_style_pad_bottom(s_search, 6, 0);
    lv_obj_set_style_pad_row(s_search, 6, 0);
    lv_obj_set_style_text_font(s_search, &watch_font_24, 0);
    lv_obj_set_style_text_color(s_search, lv_color_white(), 0);
    lv_obj_set_flex_flow(s_search, LV_FLEX_FLOW_COLUMN);
    lv_obj_remove_flag(s_search, LV_OBJ_FLAG_SCROLLABLE);

    s_search_ta = lv_textarea_create(s_search);
    lv_textarea_set_one_line(s_search_ta, true);
    lv_textarea_set_max_length(s_search_ta, 60);
    lv_textarea_set_placeholder_text(s_search_ta, tr(S_WX_SEARCH_PH));
    lv_obj_set_width(s_search_ta, LV_PCT(100));
    lv_obj_add_state(s_search_ta, LV_STATE_FOCUSED);
    lv_obj_add_event_cb(s_search_ta, ta_changed_cb, LV_EVENT_VALUE_CHANGED, NULL);

    s_search_status = lv_label_create(s_search);
    lv_obj_set_width(s_search_status, LV_PCT(100));
    lv_label_set_long_mode(s_search_status, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_style_text_font(s_search_status, &watch_font_20, 0);
    lv_obj_set_style_text_color(s_search_status, lv_color_hex(0xB0B0C0), 0);

    s_search_list = lv_list_create(s_search);
    lv_obj_set_width(s_search_list, LV_PCT(100));
    lv_obj_set_flex_grow(s_search_list, 1);
    lv_obj_set_style_bg_opa(s_search_list, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_search_list, 0, 0);
    lv_obj_set_style_pad_all(s_search_list, 0, 0);
    lv_obj_set_style_pad_row(s_search_list, 4, 0);

    lv_obj_t *kb = lv_keyboard_create(s_search);
    lv_obj_set_size(kb, LV_PCT(100), 200);
    lv_keyboard_set_textarea(kb, s_search_ta);
    lv_obj_add_event_cb(kb, search_kb_cb, LV_EVENT_READY, NULL);
    lv_obj_add_event_cb(kb, search_kb_cb, LV_EVENT_CANCEL, NULL);

    show_recent();
}

static void long_press_cb(lv_event_t *e)
{
    (void)e;
    search_open();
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
    lv_obj_set_style_pad_hor(root, UI_PAD_HOR, 0);
    lv_obj_set_style_pad_top(root, UI_APP_TOP, 0);
    lv_obj_set_style_pad_bottom(root, UI_PAD_BOTTOM, 0);
    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(root, 8, 0);
    lv_obj_add_event_cb(root, long_press_cb, LV_EVENT_LONG_PRESSED, NULL);
    s_gen = weather_generation();
    build();
    s_timer = lv_timer_create(tick, 1000, NULL);
}

static void wx_close(void)
{
    search_close();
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
