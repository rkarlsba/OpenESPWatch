/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * Month calendar. Swipe left/right (or the arrows) to change month, tap the
 * month name to jump back to today, swipe down or press BOOT to close.
 * Month and weekday names follow the watch language; weeks start Monday.
 */

#include "calendar.h"

#include <string.h>
#include <time.h>

#include "i18n.h"
#include "ui_anim.h"
#include "ui_apps.h"
#include "watch_fonts.h"

static lv_obj_t *s_root = NULL, *s_cal, *s_title;
static int s_year, s_month;            /* shown, month 1..12 */
static char s_day_names[7][8];
static const char *s_day_ptrs[7];

/* n-th item of a comma-separated list. */
static void nth(const char *list, int n, char *out, size_t len)
{
    for (int i = 0; i < n && list; i++) {
        list = strchr(list, ',');
        if (list) list++;
    }
    if (!list) {
        out[0] = '\0';
        return;
    }
    const char *end = strchr(list, ',');
    size_t k = end ? (size_t)(end - list) : strlen(list);
    if (k >= len) k = len - 1;
    memcpy(out, list, k);
    out[k] = '\0';
}

static void show(void)
{
    char month[32];
    nth(tr(S_MONTHS), s_month - 1, month, sizeof(month));
    lv_label_set_text_fmt(s_title, "%s %d", month, s_year);
    lv_calendar_set_month_shown(s_cal, s_year, s_month);
}

static void step(int delta)
{
    s_month += delta;
    if (s_month < 1) { s_month = 12; s_year--; }
    if (s_month > 12) { s_month = 1; s_year++; }
    show();
}

static void today(void)
{
    time_t now = time(NULL);
    struct tm t;
    localtime_r(&now, &t);
    s_year = t.tm_year + 1900;
    s_month = t.tm_mon + 1;
    lv_calendar_set_today_date(s_cal, s_year, s_month, t.tm_mday);
    show();
}

static void prev_cb(lv_event_t *e) { (void)e; step(-1); }
static void next_cb(lv_event_t *e) { (void)e; step(1); }
static void title_cb(lv_event_t *e) { (void)e; today(); }

static lv_obj_t *arrow(lv_obj_t *parent, const char *sym, lv_event_cb_t cb)
{
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_set_size(b, 64, 56);
    lv_obj_set_style_bg_color(b, lv_color_hex(0x2A2A32), 0);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *l = lv_label_create(b);
    lv_label_set_text(l, sym);
    lv_obj_center(l);
    return b;
}

void calendar_open(void)
{
    if (s_root) {
        return;
    }
    s_root = lv_obj_create(lv_screen_active());
    lv_obj_remove_style_all(s_root);
    lv_obj_set_size(s_root, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(s_root, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_root, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(s_root, 16, 0);
    lv_obj_set_style_pad_hor(s_root, UI_PAD_HOR, 0);
    lv_obj_set_style_pad_top(s_root, UI_PAD_TOP, 0);
    lv_obj_set_style_pad_row(s_root, 12, 0);
    lv_obj_set_style_text_font(s_root, &watch_font_24, 0);
    lv_obj_set_style_text_color(s_root, lv_color_white(), 0);
    lv_obj_set_flex_flow(s_root, LV_FLEX_FLOW_COLUMN);
    lv_obj_remove_flag(s_root, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *head = lv_obj_create(s_root);
    lv_obj_remove_style_all(head);
    lv_obj_set_size(head, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(head, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(head, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    arrow(head, LV_SYMBOL_LEFT, prev_cb);
    s_title = lv_label_create(head);
    lv_obj_set_style_text_font(s_title, &watch_font_32, 0);
    lv_obj_add_flag(s_title, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(s_title, 16);
    lv_obj_add_event_cb(s_title, title_cb, LV_EVENT_CLICKED, NULL);
    arrow(head, LV_SYMBOL_RIGHT, next_cb);

    s_cal = lv_calendar_create(s_root);
    lv_obj_set_width(s_cal, LV_PCT(100));
    lv_obj_set_flex_grow(s_cal, 1);
    lv_obj_set_style_bg_color(s_cal, lv_color_hex(0x101014), 0);
    lv_obj_set_style_border_width(s_cal, 0, 0);
    lv_obj_set_style_text_color(s_cal, lv_color_white(), 0);
    lv_obj_t *bm = lv_calendar_get_btnmatrix(s_cal);
    lv_obj_set_style_text_font(bm, &watch_font_24, 0);
    lv_obj_set_style_bg_opa(bm, LV_OPA_TRANSP, 0);
    lv_obj_set_style_text_color(bm, lv_color_white(), LV_PART_ITEMS);
    /* Taps on days do nothing; don't let them grab swipes either. */
    lv_obj_remove_flag(bm, LV_OBJ_FLAG_CLICKABLE);

    /* S_WEEKDAYS starts on Sunday; the calendar starts on Monday. */
    for (int i = 0; i < 7; i++) {
        nth(tr(S_WEEKDAYS), (i + 1) % 7, s_day_names[i], sizeof(s_day_names[i]));
        s_day_ptrs[i] = s_day_names[i];
    }
    lv_calendar_set_day_names(s_cal, s_day_ptrs);
    today();
    ui_slide_in(s_root, LV_HOR_RES);
}

void calendar_close(void)
{
    if (s_root) {
        lv_obj_delete_async(s_root);
        s_root = NULL;
    }
}

bool calendar_is_open(void)
{
    return s_root != NULL;
}

bool calendar_gesture(lv_dir_t dir)
{
    if (!s_root) {
        return false;
    }
    if (dir == LV_DIR_LEFT) step(1);
    else if (dir == LV_DIR_RIGHT) step(-1);
    else if (dir == LV_DIR_BOTTOM) calendar_close();
    return true;
}
