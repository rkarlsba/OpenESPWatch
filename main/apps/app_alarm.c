/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * Alarms: three alarms (time, every day / Monday–Friday / once, on/off),
 * the hourly chime and a sound test. Tap an alarm to set it; the switch
 * turns it on or off. The alarms themselves live in chrono.c.
 */

#include <stdio.h>

#include "chrono.h"
#include "ui_apps.h"
#include "ui_chooser.h"
#include "ui_icons.h"
#include "watch_fonts.h"

static lv_obj_t *s_root, *s_edit, *s_hour, *s_min, *s_repeat_btn;
static char *s_opts_h, *s_opts_m;
static int s_editing;
static alarm_t s_draft;

static void show(void);

static const i18n_str_t REPEAT_NAMES[ALARM_REPEAT_COUNT] = { S_ALARM_ONCE, S_ALARM_DAILY, S_ALARM_WEEKDAYS };

static const char *repeat_name(int i) { return tr(REPEAT_NAMES[i]); }

static char *options(int n)
{
    char *s = lv_malloc(n * 3 + 1);
    if (!s) return NULL;
    char *p = s;
    for (int i = 0; i < n; i++) p += sprintf(p, "%02d%s", i, i + 1 < n ? "\n" : "");
    return s;
}

static lv_obj_t *row(lv_obj_t *parent)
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

static lv_obj_t *label(lv_obj_t *parent, const lv_font_t *font, uint32_t color, const char *text)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_label_set_text(l, text);
    return l;
}

static lv_obj_t *toggle(lv_obj_t *parent, bool on, lv_event_cb_t cb, int i)
{
    lv_obj_t *sw = lv_switch_create(parent);
    lv_obj_set_size(sw, 74, 40);
    if (on) lv_obj_add_state(sw, LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(sw, lv_color_hex(0x2E9E5B), LV_PART_INDICATOR | LV_STATE_CHECKED);
    lv_obj_add_event_cb(sw, cb, LV_EVENT_VALUE_CHANGED, (void *)(intptr_t)i);
    return sw;
}

/* ---------- editor ---------- */

static void close_edit(void)
{
    ui_chooser_close();
    if (s_edit) {
        lv_obj_delete(s_edit);
        s_edit = NULL;
    }
}

static void repeat_pick(int i)
{
    s_draft.repeat = (uint8_t)i;
    lv_label_set_text(lv_obj_get_child(s_repeat_btn, 0), repeat_name(i));
}

static void repeat_cb(lv_event_t *e)
{
    (void)e;
    ui_chooser_show(tr(S_APP_ALARM), ALARM_REPEAT_COUNT, repeat_name, NULL, s_draft.repeat, repeat_pick);
}

static void save_cb(lv_event_t *e)
{
    (void)e;
    s_draft.hour = (uint8_t)lv_roller_get_selected(s_hour);
    s_draft.min = (uint8_t)lv_roller_get_selected(s_min);
    s_draft.on = true;
    chrono_set_alarm(s_editing, s_draft);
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
    lv_obj_set_style_bg_color(r, lv_color_hex(0xFFA23A), LV_PART_SELECTED);
    return r;
}

static lv_obj_t *button(lv_obj_t *parent, const char *text, uint32_t color, lv_event_cb_t cb)
{
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_set_height(b, 68);
    lv_obj_set_flex_grow(b, 1);
    lv_obj_set_style_radius(b, 34, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(color), 0);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *l = lv_label_create(b);
    lv_obj_set_style_text_font(l, &watch_font_32, 0);
    lv_label_set_text(l, text);
    lv_obj_center(l);
    return b;
}

static void edit(int i)
{
    s_editing = i;
    s_draft = chrono_alarm(i);
    s_edit = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(s_edit);
    lv_obj_set_size(s_edit, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_opa(s_edit, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(s_edit, lv_color_black(), 0);
    lv_obj_set_style_pad_hor(s_edit, 26, 0);
    lv_obj_set_style_pad_ver(s_edit, 30, 0);
    lv_obj_set_style_pad_row(s_edit, 18, 0);
    lv_obj_set_flex_flow(s_edit, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(s_edit, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_add_flag(s_edit, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(s_edit, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *t = label(s_edit, &watch_font_24, 0x9090A0, tr(S_APP_ALARM));
    (void)t;
    lv_obj_t *r = lv_obj_create(s_edit);
    lv_obj_remove_style_all(r);
    lv_obj_set_size(r, 300, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    s_hour = roller(r, s_opts_h, s_draft.hour);
    label(r, &watch_font_32, 0xFFFFFF, ":");
    s_min = roller(r, s_opts_m, s_draft.min);

    s_repeat_btn = button(s_edit, repeat_name(s_draft.repeat), 0x2A2A34, repeat_cb);
    lv_obj_set_flex_grow(s_repeat_btn, 0);
    lv_obj_set_width(s_repeat_btn, LV_PCT(100));
    lv_obj_set_style_text_font(lv_obj_get_child(s_repeat_btn, 0), &watch_font_24, 0);

    lv_obj_t *bar = lv_obj_create(s_edit);
    lv_obj_remove_style_all(bar);
    lv_obj_set_size(bar, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(bar, 14, 0);
    button(bar, LV_SYMBOL_CLOSE, 0x2A2A34, cancel_cb);
    button(bar, LV_SYMBOL_OK, 0x2E9E5B, save_cb);
}

/* ---------- list ---------- */

static void alarm_click_cb(lv_event_t *e)
{
    edit((int)(intptr_t)lv_event_get_user_data(e));
}

static void alarm_switch_cb(lv_event_t *e)
{
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    alarm_t a = chrono_alarm(i);
    a.on = lv_obj_has_state(lv_event_get_target_obj(e), LV_STATE_CHECKED);
    chrono_set_alarm(i, a);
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

static void show(void)
{
    lv_obj_clean(s_root);
    label(s_root, &watch_font_32, 0xFFFFFF, tr(S_APP_ALARM));
    for (int i = 0; i < CHRONO_ALARMS; i++) {
        alarm_t a = chrono_alarm(i);
        lv_obj_t *r = row(s_root);
        lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(r, alarm_click_cb, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)i);
        lv_obj_t *col = lv_obj_create(r);
        lv_obj_remove_style_all(col);
        lv_obj_set_size(col, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
        lv_obj_remove_flag(col, LV_OBJ_FLAG_CLICKABLE);
        char t[8];
        snprintf(t, sizeof(t), "%02d:%02d", a.hour, a.min);
        label(col, &watch_seg7i_44, a.on ? 0xFFFFFF : 0x6A6A74, t);
        label(col, &watch_font_20, 0x9090A0, repeat_name(a.repeat));
        toggle(r, a.on, alarm_switch_cb, i);
    }
    lv_obj_t *r = row(s_root);
    lv_obj_t *l = label(r, &watch_font_24, 0xE8E8F0, tr(S_ALARM_CHIME));
    lv_obj_set_flex_grow(l, 1);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
    toggle(r, chrono_chime(), chime_cb, 0);

    lv_obj_t *b = lv_button_create(s_root);
    lv_obj_set_size(b, LV_PCT(100), 60);
    lv_obj_set_style_radius(b, 30, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(0x2A2A34), 0);
    lv_obj_add_event_cb(b, test_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *bl = lv_label_create(b);
    lv_label_set_text_fmt(bl, LV_SYMBOL_VOLUME_MAX "  %s", tr(S_ALARM_TEST));
    lv_obj_center(bl);
}

static void alarm_open(lv_obj_t *root)
{
    s_root = root;
    lv_obj_set_style_pad_hor(root, 24, 0);
    lv_obj_set_style_pad_ver(root, 18, 0);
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
    s_root = s_hour = s_min = s_repeat_btn = NULL;
}

const watch_app_t app_alarm = {
    .name = S_APP_ALARM,
    .icon = ui_icon_app_alarm,
    .open = alarm_open,
    .close = alarm_close,
};
