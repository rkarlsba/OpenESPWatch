/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * Alarms: as many as CHRONO_MAX_ALARMS, each with a time, the weekdays it
 * rings on (none = once) and on/off; the hourly chime and a sound test.
 * Tap an alarm to edit it, the switch turns it on or off, + adds one.
 * The alarms themselves live in chrono.c.
 */

#include <stdio.h>
#include <string.h>

#include "chrono.h"
#include "ui_apps.h"
#include "ui_icons.h"
#include "watch_fonts.h"

#define GREEN 0x2E9E5B
#define GREY 0x2A2A34
#define ORANGE 0xFFA23A

static lv_obj_t *s_root, *s_edit, *s_hour, *s_min, *s_day_btn[7];
static char *s_opts_h, *s_opts_m;
static int s_editing;          /* index, or -1 for a new alarm */
static alarm_t s_draft;

static void show(void);

/* n-th item of a comma-separated list. */
static void nth(const char *list, int n, char *out, size_t len)
{
    for (int i = 0; i < n && list; i++) {
        list = strchr(list, ',');
        if (list) list++;
    }
    size_t k = 0;
    if (list) {
        const char *end = strchr(list, ',');
        k = end ? (size_t)(end - list) : strlen(list);
        if (k >= len) k = len - 1;
        memcpy(out, list, k);
    }
    out[k] = '\0';
}

/* The first two characters (UTF-8) of weekday wd's short name. */
static void day_abbrev(int wd, char *out, size_t len)
{
    char name[16];
    nth(tr(S_WEEKDAYS), wd, name, sizeof(name));
    size_t k = 0;
    for (int chars = 0; name[k] && chars < 2; chars++) {
        k++;
        while ((name[k] & 0xC0) == 0x80) k++;
    }
    if (k >= len) k = len - 1;
    memcpy(out, name, k);
    out[k] = '\0';
    if (out[0] >= 'a' && out[0] <= 'z') out[0] -= 32;
}

/* "Once", "Every day", "Monday–Friday", "Weekend" or "Mon, Wed, Fri". */
static void days_text(uint8_t days, char *out, size_t len)
{
    if (days == 0) snprintf(out, len, "%s", tr(S_ALARM_ONCE));
    else if (days == ALARM_EVERY_DAY) snprintf(out, len, "%s", tr(S_ALARM_DAILY));
    else if (days == ALARM_MON_FRI) snprintf(out, len, "%s", tr(S_ALARM_WEEKDAYS));
    else if (days == 0x41) snprintf(out, len, "%s", tr(S_ALARM_WEEKEND));
    else {
        size_t n = 0;
        out[0] = '\0';
        for (int i = 1; i <= 7; i++) {
            int wd = i % 7;      /* Monday first */
            if (!(days & (1 << wd))) continue;
            char name[16];
            nth(tr(S_WEEKDAYS), wd, name, sizeof(name));
            n += snprintf(out + n, n < len ? len - n : 0, "%s%s", n ? ", " : "", name);
        }
    }
}

static char *options(int n)
{
    char *s = lv_malloc(n * 3 + 1);
    if (!s) return NULL;
    char *p = s;
    for (int i = 0; i < n; i++) p += sprintf(p, "%02d%s", i, i + 1 < n ? "\n" : "");
    return s;
}

static lv_obj_t *label(lv_obj_t *parent, const lv_font_t *font, uint32_t color, const char *text)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_label_set_text(l, text);
    lv_obj_remove_flag(l, LV_OBJ_FLAG_CLICKABLE);
    return l;
}

static lv_obj_t *button(lv_obj_t *parent, const char *text, uint32_t color, lv_event_cb_t cb)
{
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_set_height(b, 64);
    lv_obj_set_flex_grow(b, 1);
    lv_obj_set_style_radius(b, 32, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(color), 0);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *l = lv_label_create(b);
    lv_obj_set_style_text_font(l, &watch_font_32, 0);
    lv_label_set_text(l, text);
    lv_obj_center(l);
    return b;
}

static lv_obj_t *hrow(lv_obj_t *parent)
{
    lv_obj_t *r = lv_obj_create(parent);
    lv_obj_remove_style_all(r);
    lv_obj_set_size(r, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(r, 10, 0);
    return r;
}

/* ---------- editor ---------- */

static void close_edit(void)
{
    if (s_edit) {
        lv_obj_delete(s_edit);
        s_edit = NULL;
    }
}

static void paint_day(int wd)
{
    bool on = s_draft.days & (1 << wd);
    lv_obj_set_style_bg_color(s_day_btn[wd], lv_color_hex(on ? ORANGE : GREY), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(s_day_btn[wd], 0), lv_color_hex(on ? 0x101010 : 0xC8C8D0), 0);
}

static void day_cb(lv_event_t *e)
{
    int wd = (int)(intptr_t)lv_event_get_user_data(e);
    s_draft.days ^= (uint8_t)(1 << wd);
    paint_day(wd);
}

static void save_cb(lv_event_t *e)
{
    (void)e;
    s_draft.hour = (uint8_t)lv_roller_get_selected(s_hour);
    s_draft.min = (uint8_t)lv_roller_get_selected(s_min);
    s_draft.on = true;
    if (s_editing < 0) chrono_add_alarm(s_draft);
    else chrono_set_alarm(s_editing, s_draft);
    close_edit();
    show();
}

static void delete_cb(lv_event_t *e)
{
    (void)e;
    if (s_editing >= 0) chrono_delete_alarm(s_editing);
    close_edit();
    show();
}

static void cancel_cb(lv_event_t *e)
{
    (void)e;
    close_edit();
}

static lv_obj_t *roller(lv_obj_t *parent, const char *opts, int sel)
{
    lv_obj_t *r = lv_roller_create(parent);
    lv_roller_set_options(r, opts, LV_ROLLER_MODE_NORMAL);
    lv_roller_set_visible_row_count(r, 3);
    lv_roller_set_selected(r, sel, LV_ANIM_OFF);
    lv_obj_set_width(r, 120);
    lv_obj_set_style_text_font(r, &watch_font_32, 0);
    lv_obj_set_style_bg_color(r, lv_color_hex(0x16161C), 0);
    lv_obj_set_style_border_width(r, 0, 0);
    lv_obj_set_style_bg_color(r, lv_color_hex(ORANGE), LV_PART_SELECTED);
    return r;
}

static void edit(int i)
{
    s_editing = i;
    s_draft = i >= 0 ? chrono_alarm(i) : (alarm_t){ 7, 0, 0, true };
    s_edit = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(s_edit);
    lv_obj_set_size(s_edit, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_opa(s_edit, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(s_edit, lv_color_black(), 0);
    lv_obj_set_style_pad_hor(s_edit, 22, 0);
    lv_obj_set_style_pad_ver(s_edit, 24, 0);
    lv_obj_set_style_pad_row(s_edit, 16, 0);
    lv_obj_set_flex_flow(s_edit, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(s_edit, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_add_flag(s_edit, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(s_edit, LV_OBJ_FLAG_SCROLLABLE);

    label(s_edit, &watch_font_24, 0x9090A0, tr(S_APP_ALARM));
    lv_obj_t *r = lv_obj_create(s_edit);
    lv_obj_remove_style_all(r);
    lv_obj_set_size(r, 300, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    s_hour = roller(r, s_opts_h, s_draft.hour);
    label(r, &watch_font_32, 0xFFFFFF, ":");
    s_min = roller(r, s_opts_m, s_draft.min);

    /* Weekday toggles, Monday first. */
    lv_obj_t *days = hrow(s_edit);
    lv_obj_set_style_pad_column(days, 4, 0);
    for (int i = 1; i <= 7; i++) {
        int wd = i % 7;
        lv_obj_t *b = lv_button_create(days);
        lv_obj_set_size(b, 48, 52);
        lv_obj_set_style_radius(b, 12, 0);
        lv_obj_set_style_pad_all(b, 0, 0);
        lv_obj_add_event_cb(b, day_cb, LV_EVENT_CLICKED, (void *)(intptr_t)wd);
        char ab[12];
        day_abbrev(wd, ab, sizeof(ab));
        lv_obj_t *l = lv_label_create(b);
        lv_obj_set_style_text_font(l, &watch_font_20, 0);
        lv_label_set_text(l, ab);
        lv_obj_center(l);
        s_day_btn[wd] = b;
        paint_day(wd);
    }

    lv_obj_t *bar = hrow(s_edit);
    if (s_editing >= 0) button(bar, LV_SYMBOL_TRASH, 0x8A2A24, delete_cb);
    button(bar, LV_SYMBOL_CLOSE, GREY, cancel_cb);
    button(bar, LV_SYMBOL_OK, GREEN, save_cb);
}

/* ---------- list ---------- */

static void alarm_click_cb(lv_event_t *e)
{
    edit((int)(intptr_t)lv_event_get_user_data(e));
}

static void add_cb(lv_event_t *e)
{
    (void)e;
    edit(-1);
}

static void alarm_switch_cb(lv_event_t *e)
{
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    alarm_t a = chrono_alarm(i);
    lv_obj_t *sw = lv_event_get_target_obj(e);
    a.on = lv_obj_has_state(sw, LV_STATE_CHECKED);
    chrono_set_alarm(i, a);
    /* Grey out the time; the list itself stays (sw is being handled). */
    lv_obj_t *time = lv_obj_get_child(lv_obj_get_child(lv_obj_get_parent(sw), 0), 0);
    lv_obj_set_style_text_color(time, lv_color_hex(a.on ? 0xFFFFFF : 0x6A6A74), 0);
}

static void chime_cb(lv_event_t *e)
{
    chrono_set_chime(lv_obj_has_state(lv_event_get_target_obj(e), LV_STATE_CHECKED));
}

static void test_cb(lv_event_t *e)
{
    (void)e;
    chrono_test();
}

static lv_obj_t *card(lv_obj_t *parent)
{
    lv_obj_t *r = lv_obj_create(parent);
    lv_obj_set_size(r, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(r, lv_color_hex(0x1C1C22), 0);
    lv_obj_set_style_border_width(r, 0, 0);
    lv_obj_set_style_radius(r, 14, 0);
    lv_obj_set_style_pad_all(r, 12, 0);
    lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_remove_flag(r, LV_OBJ_FLAG_SCROLLABLE);
    return r;
}

static lv_obj_t *toggle(lv_obj_t *parent, bool on, lv_event_cb_t cb, int i)
{
    lv_obj_t *sw = lv_switch_create(parent);
    lv_obj_set_size(sw, 74, 40);
    if (on) lv_obj_add_state(sw, LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(sw, lv_color_hex(GREEN), LV_PART_INDICATOR | LV_STATE_CHECKED);
    lv_obj_add_event_cb(sw, cb, LV_EVENT_VALUE_CHANGED, (void *)(intptr_t)i);
    return sw;
}

static void show(void)
{
    lv_obj_clean(s_root);
    lv_obj_t *head = hrow(s_root);
    label(head, &watch_font_32, 0xFFFFFF, tr(S_APP_ALARM));
    if (chrono_alarm_count() < CHRONO_MAX_ALARMS) {
        lv_obj_t *add = lv_button_create(head);
        lv_obj_set_size(add, 64, 52);
        lv_obj_set_style_radius(add, 26, 0);
        lv_obj_set_style_bg_color(add, lv_color_hex(ORANGE), 0);
        lv_obj_add_event_cb(add, add_cb, LV_EVENT_CLICKED, NULL);
        lv_obj_t *l = lv_label_create(add);
        lv_obj_set_style_text_font(l, &watch_font_32, 0);
        lv_obj_set_style_text_color(l, lv_color_hex(0x101010), 0);
        lv_label_set_text(l, LV_SYMBOL_PLUS);
        lv_obj_center(l);
    }
    for (int i = 0; i < chrono_alarm_count(); i++) {
        alarm_t a = chrono_alarm(i);
        lv_obj_t *r = card(s_root);
        lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(r, alarm_click_cb, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)i);
        lv_obj_t *col = lv_obj_create(r);
        lv_obj_remove_style_all(col);
        lv_obj_set_size(col, 240, LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
        lv_obj_remove_flag(col, LV_OBJ_FLAG_CLICKABLE);
        char t[8], d[64];
        snprintf(t, sizeof(t), "%02d:%02d", a.hour, a.min);
        days_text(a.days, d, sizeof(d));
        label(col, &watch_seg7i_44, a.on ? 0xFFFFFF : 0x6A6A74, t);
        lv_obj_t *dl = label(col, &watch_font_20, 0x9090A0, d);
        lv_obj_set_width(dl, LV_PCT(100));
        lv_label_set_long_mode(dl, LV_LABEL_LONG_MODE_WRAP);
        toggle(r, a.on, alarm_switch_cb, i);
    }
    lv_obj_t *r = card(s_root);
    lv_obj_t *l = label(r, &watch_font_24, 0xE8E8F0, tr(S_ALARM_CHIME));
    lv_obj_set_flex_grow(l, 1);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
    toggle(r, chrono_chime(), chime_cb, 0);

    lv_obj_t *b = lv_button_create(s_root);
    lv_obj_set_size(b, LV_PCT(100), 60);
    lv_obj_set_style_radius(b, 30, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(GREY), 0);
    lv_obj_add_event_cb(b, test_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *bl = lv_label_create(b);
    lv_label_set_text_fmt(bl, LV_SYMBOL_VOLUME_MAX "  %s", tr(S_ALARM_TEST));
    lv_obj_center(bl);
}

static void alarm_open(lv_obj_t *root)
{
    s_root = root;
    lv_obj_set_style_pad_hor(root, UI_PAD_HOR, 0);
    lv_obj_set_style_pad_top(root, UI_APP_TOP, 0);
    lv_obj_set_style_pad_bottom(root, UI_PAD_BOTTOM, 0);
    lv_obj_set_style_pad_row(root, 10, 0);
    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
    lv_obj_add_flag(root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(root, LV_DIR_VER);
    s_opts_h = options(24);
    s_opts_m = options(60);
    if (!s_opts_h || !s_opts_m) return;
    show();
}

static void alarm_close(void)
{
    close_edit();
    lv_free(s_opts_h);
    lv_free(s_opts_m);
    s_opts_h = s_opts_m = NULL;
    s_root = s_hour = s_min = NULL;
}

const watch_app_t app_alarm = {
    .name = S_APP_ALARM,
    .icon = ui_icon_app_alarm,
    .open = alarm_open,
    .close = alarm_close,
};
