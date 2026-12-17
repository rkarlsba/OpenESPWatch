/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * Stopwatch and kitchen timer in one app. Two tabs at the top, each
 * showing its own time live, so one can be watched while the other runs.
 *
 * Stopwatch: minutes and seconds in large LCD segments, hundredths below,
 * start/stop and lap/reset, laps newest first (esp_timer, keeps running
 * with the app closed).
 * Timer: set with +10 s / +1 min / +5 min / clear, start; while running
 * pause/resume, reset and +1 min. The countdown lives in chrono.c, so it
 * rings with the app closed.
 */

#include <stdio.h>
#include <string.h>

#include "esp_timer.h"

#include "chrono.h"
#include "ui_apps.h"
#include "ui_icons.h"
#include "watch_fonts.h"

#define MAX_LAPS 30
#define GREEN 0x2E9E5B
#define RED 0xD9483B
#define GREY 0x2A2A34
#define ORANGE 0xFFA23A
/* Body under the tabs (which sit under the status line), ending clear of
 * the lower corners. */
#define BODY_Y (UI_STATUS_H + 74)
#define BODY_H (LV_VER_RES - BODY_Y - UI_PAD_BOTTOM)

/* Stopwatch state (kept while the app is closed). */
static bool s_running;
static int64_t s_start_us, s_acc_us;
static uint32_t s_laps[MAX_LAPS];   /* total time at each lap, ms */
static int s_nlaps;

static int s_tab;                   /* 0 stopwatch, 1 timer */
static uint32_t s_draft_s;          /* timer length being set */

static lv_obj_t *s_root, *s_body, *s_tab_btn[2], *s_tab_time[2];
static lv_obj_t *s_time, *s_hund, *s_hours, *s_laps_box, *s_left, *s_right, *s_bar;
static lv_timer_t *s_timer;
static int s_shown_s = -1, s_shown_cs = -1;
static bool s_timer_view_active;

static void show(void);

static int64_t elapsed_us(void)
{
    return s_acc_us + (s_running ? esp_timer_get_time() - s_start_us : 0);
}

static void fmt(char *buf, size_t len, uint32_t ms)
{
    uint32_t m = ms / 60000 % 100, s = ms / 1000 % 60, cs = ms / 10 % 100;
    snprintf(buf, len, "%02lu:%02lu.%02lu", (unsigned long)m, (unsigned long)s, (unsigned long)cs);
}

static void mmss(char *buf, size_t len, uint32_t s)
{
    snprintf(buf, len, "%02lu:%02lu", (unsigned long)(s / 60 % 100), (unsigned long)(s % 60));
}

static uint32_t timer_left_s(void)
{
    return (chrono_timer_left_ms() + 999) / 1000;
}

/* ---------- widgets ---------- */

static lv_obj_t *seg(lv_obj_t *parent, const lv_font_t *font, const char *ghost, lv_align_t al, int x, int y)
{
    lv_obj_t *g = lv_label_create(parent);
    lv_obj_set_style_text_font(g, font, 0);
    lv_obj_set_style_text_color(g, lv_color_white(), 0);
    lv_obj_set_style_text_opa(g, 22, 0);
    lv_label_set_text(g, ghost);
    lv_obj_align(g, al, x, y);
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_white(), 0);
    lv_label_set_text(l, "");
    lv_obj_align(l, al, x, y);
    return l;
}

static lv_obj_t *pill(lv_obj_t *parent, const char *text, uint32_t color, lv_event_cb_t cb, int w, int h,
                      intptr_t arg)
{
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_set_size(b, w, h);
    lv_obj_set_style_radius(b, h / 2, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(color), 0);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, (void *)arg);
    lv_obj_t *l = lv_label_create(b);
    lv_obj_set_style_text_font(l, h >= 70 ? &watch_font_32 : &watch_font_24, 0);
    lv_label_set_text(l, text);
    lv_obj_center(l);
    return b;
}

static void set_pill(lv_obj_t *b, const char *text, uint32_t color)
{
    lv_obj_set_style_bg_color(b, lv_color_hex(color), 0);
    lv_label_set_text(lv_obj_get_child(b, 0), text);
}

static lv_obj_t *row(lv_obj_t *parent, int y)
{
    lv_obj_t *r = lv_obj_create(parent);
    lv_obj_remove_style_all(r);
    lv_obj_set_size(r, 360, LV_SIZE_CONTENT);
    lv_obj_align(r, LV_ALIGN_TOP_MID, 0, y);
    lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    return r;
}

/* ---------- tabs ---------- */

/* Only redraw when the text or colour actually changes. */
static void set_live(lv_obj_t *l, const char *text, uint32_t color)
{
    if (strcmp(lv_label_get_text(l), text) != 0) lv_label_set_text(l, text);
    lv_color_t c = lv_color_hex(color);
    if (!lv_color_eq(lv_obj_get_style_text_color(l, 0), c)) lv_obj_set_style_text_color(l, c, 0);
}

static void update_tabs(void)
{
    char buf[12];
    uint32_t sw = (uint32_t)(elapsed_us() / 1000000);
    mmss(buf, sizeof(buf), sw);
    set_live(s_tab_time[0], buf, s_running ? GREEN : 0x9090A0);
    mmss(buf, sizeof(buf), chrono_timer_active() ? timer_left_s() : s_draft_s);
    set_live(s_tab_time[1], buf, chrono_timer_running() ? ORANGE : 0x9090A0);
}

static void tab_cb(lv_event_t *e)
{
    int t = (int)(intptr_t)lv_event_get_user_data(e);
    if (t == s_tab) return;
    s_tab = t;
    show();
}

static void make_tabs(void)
{
    static const i18n_str_t names[2] = { S_APP_STOPWATCH, S_APP_TIMER };
    lv_obj_t *r = row(s_root, UI_STATUS_H + 2);
    for (int i = 0; i < 2; i++) {
        lv_obj_t *b = lv_obj_create(r);
        lv_obj_set_size(b, 176, LV_SIZE_CONTENT);
        lv_obj_set_style_radius(b, 16, 0);
        lv_obj_set_style_border_width(b, i == s_tab ? 2 : 0, 0);
        lv_obj_set_style_border_color(b, lv_color_hex(i ? ORANGE : GREEN), 0);
        lv_obj_set_style_bg_color(b, lv_color_hex(i == s_tab ? 0x22222A : 0x141418), 0);
        lv_obj_set_style_pad_ver(b, 6, 0);
        lv_obj_set_flex_flow(b, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(b, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_remove_flag(b, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(b, tab_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        lv_obj_t *n = lv_label_create(b);
        lv_obj_set_style_text_font(n, &watch_font_20, 0);
        lv_obj_set_style_text_color(n, lv_color_hex(i == s_tab ? 0xFFFFFF : 0x9090A0), 0);
        lv_label_set_text(n, tr(names[i]));
        lv_obj_remove_flag(n, LV_OBJ_FLAG_CLICKABLE);
        s_tab_time[i] = lv_label_create(b);
        lv_obj_set_style_text_font(s_tab_time[i], &watch_font_24, 0);
        lv_obj_remove_flag(s_tab_time[i], LV_OBJ_FLAG_CLICKABLE);
        s_tab_btn[i] = b;
    }
}

/* ---------- stopwatch ---------- */

static void sw_buttons(void)
{
    if (s_running) {
        set_pill(s_right, LV_SYMBOL_PAUSE, RED);
        set_pill(s_left, tr(S_SW_LAP), GREY);
    } else {
        set_pill(s_right, LV_SYMBOL_PLAY, GREEN);
        set_pill(s_left, LV_SYMBOL_REFRESH, GREY);
    }
}

static void sw_laps(void)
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

static void sw_update(void)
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

static void sw_right_cb(lv_event_t *e)
{
    (void)e;
    if (s_running) {
        s_acc_us += esp_timer_get_time() - s_start_us;
        s_running = false;
    } else {
        s_start_us = esp_timer_get_time();
        s_running = true;
    }
    sw_buttons();
    sw_update();
}

static void sw_left_cb(lv_event_t *e)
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
    sw_laps();
    sw_update();
}

static void sw_show(void)
{
    s_time = seg(s_body, &watch_seg7i_88, "88:88", LV_ALIGN_TOP_MID, -4, 10);
    s_hund = seg(s_body, &watch_seg7i_44, "88", LV_ALIGN_TOP_RIGHT, -30, 108);
    s_hours = lv_label_create(s_body);
    lv_obj_set_style_text_font(s_hours, &watch_font_32, 0);
    lv_obj_set_style_text_color(s_hours, lv_color_hex(0x9090A0), 0);
    lv_label_set_text(s_hours, "");
    lv_obj_align(s_hours, LV_ALIGN_TOP_LEFT, 30, 114);
    lv_obj_t *r = row(s_body, 168);
    s_left = pill(r, "", GREY, sw_left_cb, 168, 76, 0);
    s_right = pill(r, "", GREEN, sw_right_cb, 168, 76, 0);
    s_laps_box = lv_obj_create(s_body);
    lv_obj_remove_style_all(s_laps_box);
    lv_obj_set_size(s_laps_box, 360, BODY_H - 252);
    lv_obj_align(s_laps_box, LV_ALIGN_TOP_MID, 0, 252);
    lv_obj_set_flex_flow(s_laps_box, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(s_laps_box, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(s_laps_box, 6, 0);
    lv_obj_set_scroll_dir(s_laps_box, LV_DIR_VER);
    s_shown_s = s_shown_cs = -1;
    sw_buttons();
    sw_laps();
    sw_update();
}

/* ---------- timer ---------- */

static void tm_update(void)
{
    char buf[8];
    bool active = chrono_timer_active();
    uint32_t s = active ? timer_left_s() : s_draft_s;
    mmss(buf, sizeof(buf), s);
    set_live(s_time, buf, 0xFFFFFF);
    if (active) {
        uint32_t total = chrono_timer_last() * 1000;
        lv_bar_set_value(s_bar, total ? (int32_t)((uint64_t)chrono_timer_left_ms() * 1000 / total) : 0, LV_ANIM_OFF);
    }
}

static void add_cb(lv_event_t *e)
{
    uint32_t s = (uint32_t)(intptr_t)lv_event_get_user_data(e);
    if (chrono_timer_active()) {
        chrono_timer_add(s);
    } else if (s == 0) {
        s_draft_s = 0;
    } else {
        s_draft_s += s;
        if (s_draft_s > 99 * 60 + 59) s_draft_s = 99 * 60 + 59;
    }
    tm_update();
}

static void tm_start_cb(lv_event_t *e)
{
    (void)e;
    if (chrono_timer_active()) {
        if (chrono_timer_running()) chrono_timer_pause();
        else chrono_timer_resume();
        set_pill(s_right, chrono_timer_running() ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY,
                 chrono_timer_running() ? RED : GREEN);
        return;
    }
    if (s_draft_s == 0) return;
    chrono_timer_start(s_draft_s);
    show();
}

static void tm_reset_cb(lv_event_t *e)
{
    (void)e;
    chrono_timer_reset();
    show();
}

static void chip(lv_obj_t *parent, const char *text, uint32_t seconds)
{
    pill(parent, text, GREY, add_cb, 84, 56, (intptr_t)seconds);
}

static void tm_show(void)
{
    s_timer_view_active = chrono_timer_active();
    s_time = seg(s_body, &watch_seg7i_88, "88:88", LV_ALIGN_TOP_MID, -4, 10);
    if (!s_timer_view_active) {
        lv_obj_t *r = row(s_body, 128);
        chip(r, "+10s", 10);
        chip(r, "+1m", 60);
        chip(r, "+5m", 300);
        chip(r, LV_SYMBOL_BACKSPACE, 0);
        lv_obj_t *r2 = row(s_body, 214);
        s_right = pill(r2, LV_SYMBOL_PLAY, GREEN, tm_start_cb, 360, 76, 0);
    } else {
        s_bar = lv_bar_create(s_body);
        lv_obj_set_size(s_bar, 340, 10);
        lv_obj_align(s_bar, LV_ALIGN_TOP_MID, 0, 124);
        lv_bar_set_range(s_bar, 0, 1000);
        lv_obj_set_style_bg_color(s_bar, lv_color_hex(0x1E1E24), 0);
        lv_obj_set_style_bg_color(s_bar, lv_color_hex(ORANGE), LV_PART_INDICATOR);
        lv_obj_t *r = row(s_body, 158);
        s_left = pill(r, LV_SYMBOL_REFRESH, GREY, tm_reset_cb, 168, 76, 0);
        s_right = pill(r, chrono_timer_running() ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY,
                       chrono_timer_running() ? RED : GREEN, tm_start_cb, 168, 76, 0);
        lv_obj_t *r2 = row(s_body, 250);
        pill(r2, "+1 min", GREY, add_cb, 360, 60, 60);
    }
    tm_update();
}

/* ---------- app ---------- */

static void show(void)
{
    lv_obj_clean(s_root);
    s_time = s_hund = s_hours = s_laps_box = s_left = s_right = s_bar = NULL;
    make_tabs();
    s_body = lv_obj_create(s_root);
    lv_obj_remove_style_all(s_body);
    lv_obj_set_size(s_body, LV_PCT(100), BODY_H);
    lv_obj_align(s_body, LV_ALIGN_TOP_MID, 0, BODY_Y);
    lv_obj_remove_flag(s_body, LV_OBJ_FLAG_SCROLLABLE);
    if (s_tab == 0) sw_show();
    else tm_show();
    update_tabs();
}

static void tick(lv_timer_t *t)
{
    (void)t;
    if (s_tab == 0) {
        if (s_running) sw_update();
    } else if (s_timer_view_active != chrono_timer_active()) {
        show();   /* finished or reset elsewhere */
        return;
    } else if (s_timer_view_active) {
        tm_update();
    }
    update_tabs();
}

static void sw_open(lv_obj_t *root)
{
    s_root = root;
    lv_obj_remove_flag(root, LV_OBJ_FLAG_SCROLLABLE);
    if (!s_draft_s) s_draft_s = chrono_timer_last();
    /* Open on whichever is running; the timer if both or neither was last used. */
    if (chrono_timer_active() && !s_running) s_tab = 1;
    else if (s_running && !chrono_timer_active()) s_tab = 0;
    show();
    s_timer = lv_timer_create(tick, 40, NULL);
}

static void sw_close(void)
{
    if (s_timer) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
    s_root = s_body = s_time = s_hund = s_hours = s_laps_box = s_left = s_right = s_bar = NULL;
    s_tab_btn[0] = s_tab_btn[1] = s_tab_time[0] = s_tab_time[1] = NULL;
}

const watch_app_t app_stopwatch = {
    .name = S_APP_STOPWATCH,
    .icon = ui_icon_app_stopwatch,
    .open = sw_open,
    .close = sw_close,
};
