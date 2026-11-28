/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * Countdown timer: pick minutes and seconds, start; then the time left in
 * segments inside a ring, pause/resume and reset. The countdown itself
 * lives in chrono.c, so it rings with the app closed.
 */

#include <stdio.h>

#include "chrono.h"
#include "ui_apps.h"
#include "ui_icons.h"
#include "watch_fonts.h"

static lv_obj_t *s_root, *s_min, *s_sec, *s_left, *s_arc, *s_pause;
static lv_timer_t *s_timer;
static bool s_active_view;
static char *s_opts_min, *s_opts_sec;

static void show(void);

static char *options(int n)
{
    char *s = lv_malloc(n * 3 + 1);
    if (!s) return NULL;
    char *p = s;
    for (int i = 0; i < n; i++) p += sprintf(p, "%02d%s", i, i + 1 < n ? "\n" : "");
    return s;
}

static lv_obj_t *round_button(lv_obj_t *parent, const char *text, uint32_t color, lv_event_cb_t cb)
{
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_set_size(b, 160, 76);
    lv_obj_set_style_radius(b, 38, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(color), 0);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *l = lv_label_create(b);
    lv_obj_set_style_text_font(l, &watch_font_32, 0);
    lv_label_set_text(l, text);
    lv_obj_center(l);
    return b;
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
    lv_obj_set_style_bg_color(r, lv_color_hex(0x2E9E5B), LV_PART_SELECTED);
    return r;
}

static void start_cb(lv_event_t *e)
{
    (void)e;
    uint32_t s = lv_roller_get_selected(s_min) * 60 + lv_roller_get_selected(s_sec);
    if (s == 0) return;
    chrono_timer_start(s);
    show();
}

static void pause_cb(lv_event_t *e)
{
    (void)e;
    if (chrono_timer_running()) chrono_timer_pause();
    else chrono_timer_resume();
    lv_label_set_text(lv_obj_get_child(s_pause, 0), chrono_timer_running() ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY);
}

static void reset_cb(lv_event_t *e)
{
    (void)e;
    chrono_timer_reset();
    show();
}

static void update(void)
{
    uint32_t ms = chrono_timer_left_ms();
    uint32_t s = (ms + 999) / 1000;
    char buf[8];
    snprintf(buf, sizeof(buf), "%02lu:%02lu", (unsigned long)(s / 60 % 100), (unsigned long)(s % 60));
    lv_label_set_text(s_left, buf);
    uint32_t total = chrono_timer_last() * 1000;
    lv_arc_set_value(s_arc, total ? (int32_t)((uint64_t)ms * 1000 / total) : 0);
}

static void tick(lv_timer_t *t)
{
    (void)t;
    if (s_active_view != chrono_timer_active()) show();
    else if (s_active_view) update();
}

static void show(void)
{
    lv_obj_clean(s_root);
    s_min = s_sec = s_left = s_arc = s_pause = NULL;
    s_active_view = chrono_timer_active();
    lv_obj_t *title = lv_label_create(s_root);
    lv_obj_set_style_text_color(title, lv_color_hex(0x9090A0), 0);
    lv_label_set_text(title, tr(S_APP_TIMER));
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 12);

    lv_obj_t *bar = lv_obj_create(s_root);
    lv_obj_remove_style_all(bar);
    lv_obj_set_size(bar, 360, 80);
    lv_obj_align(bar, LV_ALIGN_BOTTOM_MID, 0, -24);
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    if (!s_active_view) {
        uint32_t last = chrono_timer_last();
        lv_obj_t *row = lv_obj_create(s_root);
        lv_obj_remove_style_all(row);
        lv_obj_set_size(row, 300, LV_SIZE_CONTENT);
        lv_obj_align(row, LV_ALIGN_CENTER, 0, -30);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        s_min = roller(row, s_opts_min, last / 60 % 100);
        lv_obj_t *colon = lv_label_create(row);
        lv_obj_set_style_text_font(colon, &watch_font_32, 0);
        lv_label_set_text(colon, ":");
        s_sec = roller(row, s_opts_sec, last % 60);
        lv_obj_t *b = round_button(bar, LV_SYMBOL_PLAY, 0x2E9E5B, start_cb);
        lv_obj_set_width(b, 360);
        return;
    }
    s_arc = lv_arc_create(s_root);
    lv_obj_set_size(s_arc, 330, 330);
    lv_obj_align(s_arc, LV_ALIGN_CENTER, 0, -40);
    lv_arc_set_rotation(s_arc, 270);
    lv_arc_set_bg_angles(s_arc, 0, 360);
    lv_arc_set_range(s_arc, 0, 1000);
    lv_obj_remove_style(s_arc, NULL, LV_PART_KNOB);
    lv_obj_remove_flag(s_arc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_width(s_arc, 8, LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_arc, lv_color_hex(0x1E1E24), LV_PART_MAIN);
    lv_obj_set_style_arc_width(s_arc, 8, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(s_arc, lv_color_hex(0xFFA23A), LV_PART_INDICATOR);
    s_left = lv_label_create(s_root);
    lv_obj_set_style_text_font(s_left, &watch_seg7i_44, 0);
    lv_obj_set_style_text_color(s_left, lv_color_white(), 0);
    lv_obj_align(s_left, LV_ALIGN_CENTER, 0, -40);
    round_button(bar, LV_SYMBOL_REFRESH, 0x2A2A34, reset_cb);
    s_pause = round_button(bar, chrono_timer_running() ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY, 0x2A2A34, pause_cb);
    update();
}

static void timer_open(lv_obj_t *root)
{
    s_root = root;
    lv_obj_remove_flag(root, LV_OBJ_FLAG_SCROLLABLE);
    s_opts_min = options(100);
    s_opts_sec = options(60);
    if (!s_opts_min || !s_opts_sec) return;
    show();
    s_timer = lv_timer_create(tick, 200, NULL);
}

static void timer_close(void)
{
    if (s_timer) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
    lv_free(s_opts_min);
    lv_free(s_opts_sec);
    s_opts_min = s_opts_sec = NULL;
    s_root = s_min = s_sec = s_left = s_arc = s_pause = NULL;
}

const watch_app_t app_timer = {
    .name = S_APP_TIMER,
    .icon = ui_icon_app_timer,
    .open = timer_open,
    .close = timer_close,
};
