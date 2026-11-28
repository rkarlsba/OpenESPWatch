/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * Stopwatch: minutes and seconds in large LCD segments, hundredths below,
 * start/stop and lap/reset, laps listed newest first. It keeps running
 * with the app closed (the time base is esp_timer).
 */

#include <stdio.h>

#include "esp_timer.h"

#include "ui_apps.h"
#include "ui_icons.h"
#include "watch_fonts.h"

#define MAX_LAPS 30

static bool s_running;
static int64_t s_start_us, s_acc_us;    /* running since s_start_us, plus earlier runs */
static uint32_t s_laps[MAX_LAPS];       /* total time at each lap, ms */
static int s_nlaps;

static lv_obj_t *s_time, *s_hund, *s_hours, *s_laps_box, *s_left, *s_right;
static lv_timer_t *s_timer;
static int s_shown_s = -1, s_shown_cs = -1;

static int64_t elapsed_us(void)
{
    return s_acc_us + (s_running ? esp_timer_get_time() - s_start_us : 0);
}

static void set_button(lv_obj_t *b, const char *sym, uint32_t color)
{
    lv_obj_set_style_bg_color(b, lv_color_hex(color), 0);
    lv_label_set_text(lv_obj_get_child(b, 0), sym);
}

static void refresh_buttons(void)
{
    if (s_running) {
        set_button(s_right, LV_SYMBOL_PAUSE, 0xD9483B);
        set_button(s_left, tr(S_SW_LAP), 0x2A2A34);
    } else {
        set_button(s_right, LV_SYMBOL_PLAY, 0x2E9E5B);
        set_button(s_left, LV_SYMBOL_REFRESH, 0x2A2A34);
    }
}

static void fmt(char *buf, size_t len, uint32_t ms)
{
    uint32_t m = ms / 60000 % 100, s = ms / 1000 % 60, cs = ms / 10 % 100;
    snprintf(buf, len, "%02lu:%02lu.%02lu", (unsigned long)m, (unsigned long)s, (unsigned long)cs);
}

static void show_laps(void)
{
    lv_obj_clean(s_laps_box);
    for (int i = s_nlaps - 1; i >= 0; i--) {
        uint32_t split = s_laps[i] - (i ? s_laps[i - 1] : 0);
        char a[16], b[16];
        fmt(a, sizeof(a), split);
        fmt(b, sizeof(b), s_laps[i]);
        lv_obj_t *l = lv_label_create(s_laps_box);
        lv_obj_set_style_text_color(l, lv_color_hex(0xC8C8D0), 0);
        lv_label_set_text_fmt(l, "#%-2d  %s   %s", i + 1, a, b);
    }
}

static void update(void)
{
    uint32_t ms = (uint32_t)(elapsed_us() / 1000);
    int sec = ms / 1000, cs = ms / 10 % 100;
    if (sec != s_shown_s) {
        s_shown_s = sec;
        char buf[12];
        snprintf(buf, sizeof(buf), "%02d:%02d", sec / 60 % 60, sec % 60);
        lv_label_set_text(s_time, buf);
        if (sec >= 3600) lv_label_set_text_fmt(s_hours, "%dh", sec / 3600);
        else lv_label_set_text(s_hours, "");
    }
    if (cs != s_shown_cs) {
        s_shown_cs = cs;
        char buf[4];
        snprintf(buf, sizeof(buf), "%02d", cs);
        lv_label_set_text(s_hund, buf);
    }
}

static void tick(lv_timer_t *t)
{
    (void)t;
    if (s_running) update();
}

static void right_cb(lv_event_t *e)
{
    (void)e;
    if (s_running) {
        s_acc_us += esp_timer_get_time() - s_start_us;
        s_running = false;
    } else {
        s_start_us = esp_timer_get_time();
        s_running = true;
    }
    refresh_buttons();
    update();
}

static void left_cb(lv_event_t *e)
{
    (void)e;
    if (s_running) {
        if (s_nlaps == MAX_LAPS) {
            for (int i = 1; i < MAX_LAPS; i++) s_laps[i - 1] = s_laps[i];
            s_nlaps--;
        }
        s_laps[s_nlaps++] = (uint32_t)(elapsed_us() / 1000);
    } else {
        s_acc_us = 0;
        s_nlaps = 0;
    }
    show_laps();
    update();
}

static lv_obj_t *seg(lv_obj_t *root, const lv_font_t *font, const char *ghost, lv_align_t al, int x, int y)
{
    lv_obj_t *g = lv_label_create(root);
    lv_obj_set_style_text_font(g, font, 0);
    lv_obj_set_style_text_color(g, lv_color_white(), 0);
    lv_obj_set_style_text_opa(g, 22, 0);
    lv_label_set_text(g, ghost);
    lv_obj_align(g, al, x, y);
    lv_obj_t *l = lv_label_create(root);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_white(), 0);
    lv_obj_align(l, al, x, y);
    return l;
}

static lv_obj_t *round_button(lv_obj_t *root, lv_event_cb_t cb, lv_align_t al, int x, int y)
{
    lv_obj_t *b = lv_button_create(root);
    lv_obj_set_size(b, 160, 76);
    lv_obj_set_style_radius(b, 38, 0);
    lv_obj_align(b, al, x, y);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *l = lv_label_create(b);
    lv_obj_set_style_text_font(l, &watch_font_32, 0);
    lv_obj_center(l);
    return b;
}

static void sw_open(lv_obj_t *root)
{
    lv_obj_remove_flag(root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *title = lv_label_create(root);
    lv_obj_set_style_text_color(title, lv_color_hex(0x9090A0), 0);
    lv_label_set_text(title, tr(S_APP_STOPWATCH));
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 12);

    s_time = seg(root, &watch_seg7i_88, "88:88", LV_ALIGN_TOP_MID, -4, 62);
    s_hund = seg(root, &watch_seg7i_44, "88", LV_ALIGN_TOP_RIGHT, -36, 164);
    s_hours = lv_label_create(root);
    lv_obj_set_style_text_font(s_hours, &watch_font_32, 0);
    lv_obj_set_style_text_color(s_hours, lv_color_hex(0x9090A0), 0);
    lv_label_set_text(s_hours, "");
    lv_obj_align(s_hours, LV_ALIGN_TOP_LEFT, 36, 170);

    s_left = round_button(root, left_cb, LV_ALIGN_TOP_LEFT, 28, 228);
    s_right = round_button(root, right_cb, LV_ALIGN_TOP_RIGHT, -28, 228);

    s_laps_box = lv_obj_create(root);
    lv_obj_remove_style_all(s_laps_box);
    lv_obj_set_size(s_laps_box, 360, 180);
    lv_obj_align(s_laps_box, LV_ALIGN_TOP_MID, 0, 318);
    lv_obj_set_flex_flow(s_laps_box, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(s_laps_box, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(s_laps_box, 6, 0);
    lv_obj_set_scroll_dir(s_laps_box, LV_DIR_VER);

    s_shown_s = s_shown_cs = -1;
    refresh_buttons();
    show_laps();
    update();
    s_timer = lv_timer_create(tick, 40, NULL);
}

static void sw_close(void)
{
    if (s_timer) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
    s_time = s_hund = s_hours = s_laps_box = s_left = s_right = NULL;
}

const watch_app_t app_stopwatch = {
    .name = S_APP_STOPWATCH,
    .icon = ui_icon_app_stopwatch,
    .open = sw_open,
    .close = sw_close,
};
