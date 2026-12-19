/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * Steps: today's count in big segment digits, and a bar for each of the
 * last seven days. Tap a bar to see that day's count; the number shows
 * today again after a while.
 */

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "steps.h"
#include "ui_apps.h"
#include "ui_icons.h"
#include "watch_fonts.h"

#define NBARS      (STEPS_DAYS)          /* today and the six days before */
#define BAR_W      34
#define BAR_GAP    12
#define CHART_H    150
#define MIN_SCALE  1000
#define SHOW_MS    5000                   /* a tapped day stays this long */

#define C_TODAY    0x4CD964
#define C_PAST     0x2E7D4F
#define C_PICKED   0xE8F5E9

static lv_obj_t *s_num, *s_day, *s_bar[NBARS];
static lv_timer_t *s_timer;
static int s_picked = -1;                /* days ago, -1: today */
static uint32_t s_picked_tick;

/* Bar i is `NBARS - 1 - i` days ago: today on the right. */
static int ago_of(int i)
{
    return NBARS - 1 - i;
}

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

/* At most n characters (not bytes) of a UTF-8 string. */
static void utf8_cut(char *s, int n)
{
    int chars = 0;
    for (char *p = s; *p; p++) {
        if ((*p & 0xC0) != 0x80 && chars++ == n) {
            *p = '\0';
            return;
        }
    }
}

static int wday_ago(int ago)
{
    time_t now = time(NULL) - (time_t)ago * 86400;
    struct tm tm;
    localtime_r(&now, &tm);
    return tm.tm_wday;
}

static void refresh(lv_timer_t *t)
{
    (void)t;
    if (s_picked >= 0 && lv_tick_elaps(s_picked_tick) > SHOW_MS) s_picked = -1;

    uint32_t v[NBARS], max = MIN_SCALE;
    for (int i = 0; i < NBARS; i++) {
        v[i] = steps_day(ago_of(i));
        if (v[i] > max) max = v[i];
    }
    for (int i = 0; i < NBARS; i++) {
        int h = (int)((uint64_t)v[i] * CHART_H / max);
        if (h < 4) h = 4;
        lv_obj_set_height(s_bar[i], h);
        int ago = ago_of(i);
        uint32_t c = ago == s_picked ? C_PICKED : ago == 0 ? C_TODAY : C_PAST;
        lv_obj_set_style_bg_color(s_bar[i], lv_color_hex(c), 0);
    }

    int ago = s_picked >= 0 ? s_picked : 0;
    lv_label_set_text_fmt(s_num, "%lu", (unsigned long)v[NBARS - 1 - ago]);
    char wd[16];
    nth(tr(S_WEEKDAYS), wday_ago(ago), wd, sizeof(wd));
    lv_label_set_text(s_day, wd);
}

static void bar_click_cb(lv_event_t *e)
{
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    s_picked = ago_of(i);
    s_picked_tick = lv_tick_get();
    refresh(NULL);
}

static lv_obj_t *text(lv_obj_t *parent, const lv_font_t *font, uint32_t colour)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(colour), 0);
    lv_label_set_text(l, "");
    return l;
}

static void steps_open(lv_obj_t *root)
{
    lv_obj_remove_flag(root, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = text(root, &watch_font_32, 0xFFFFFF);
    lv_label_set_text(title, tr(S_APP_STEPS));
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, UI_PAD_HOR, UI_APP_TOP);

    s_num = text(root, &watch_seg7_80, C_TODAY);
    lv_obj_align(s_num, LV_ALIGN_TOP_MID, 0, UI_APP_TOP + 60);
    s_day = text(root, &watch_font_24, 0x9090A0);
    lv_obj_align(s_day, LV_ALIGN_TOP_MID, 0, UI_APP_TOP + 156);

    /* The bars stand on a common baseline; a tap anywhere in a column
     * picks that day. */
    int total = NBARS * BAR_W + (NBARS - 1) * BAR_GAP;
    int x0 = (410 - total) / 2;
    int base = 502 - UI_PAD_BOTTOM - 40;
    for (int i = 0; i < NBARS; i++) {
        int x = x0 + i * (BAR_W + BAR_GAP);
        lv_obj_t *col = lv_obj_create(root);
        lv_obj_remove_style_all(col);
        lv_obj_set_pos(col, x - BAR_GAP / 2, base - CHART_H);
        lv_obj_set_size(col, BAR_W + BAR_GAP, CHART_H + 36);
        lv_obj_remove_flag(col, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_event_cb(col, bar_click_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);

        s_bar[i] = lv_obj_create(col);
        lv_obj_remove_style_all(s_bar[i]);
        lv_obj_set_width(s_bar[i], BAR_W);
        lv_obj_set_style_radius(s_bar[i], 6, 0);
        lv_obj_set_style_bg_opa(s_bar[i], LV_OPA_COVER, 0);
        lv_obj_remove_flag(s_bar[i], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_align(s_bar[i], LV_ALIGN_BOTTOM_MID, 0, -36);   /* grows upwards */

        char wd[16];
        nth(tr(S_WEEKDAYS), wday_ago(ago_of(i)), wd, sizeof(wd));
        lv_obj_t *l = text(col, &watch_font_20, 0x9090A0);
        utf8_cut(wd, 3);
        lv_label_set_text(l, wd);
        lv_obj_align(l, LV_ALIGN_BOTTOM_MID, 0, -6);
        lv_obj_remove_flag(l, LV_OBJ_FLAG_CLICKABLE);
    }

    s_picked = -1;
    refresh(NULL);
    s_timer = lv_timer_create(refresh, 1000, NULL);
}

static void steps_close(void)
{
    if (s_timer) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
    s_num = s_day = NULL;
    memset(s_bar, 0, sizeof(s_bar));
}

const watch_app_t app_steps = {
    .name = S_APP_STEPS,
    .icon = ui_icon_app_steps,
    .open = steps_open,
    .close = steps_close,
};
