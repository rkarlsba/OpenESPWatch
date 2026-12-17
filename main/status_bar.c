/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * Status line (status_bar.h). It belongs to the screen, not the top layer,
 * so dialogs and keyboards an app opens later still cover it. Touches pass
 * through it. Its timer runs only while it is shown, so a dark watch gets
 * no extra wake-ups.
 */

#include "status_bar.h"

#include <time.h>

#include "lvgl.h"

#include "ble_time.h"
#include "power.h"
#include "screen_power.h"
#include "ui_apps.h"
#include "watch_fonts.h"
#include "wifi_mgr.h"

#define TICK_MS         1000
#define BATTERY_MS      30000   /* the PMU is asked this often (I2C) */
#define LOW_PERCENT     15

#define GREY    0x707078
#define GREEN   0x4CD964
#define BLUE    0x4A90E2
#define RED     0xFF453A
#define YELLOW  0xFFD60A

static lv_obj_t *s_bar;
static lv_obj_t *s_bt, *s_wifi, *s_time, *s_batt;
static lv_timer_t *s_timer;
static power_status_t s_power;
static uint32_t s_power_tick;
static bool s_have_power;

static lv_obj_t *label(lv_obj_t *parent, const lv_font_t *font)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_label_set_text(l, "");
    return l;
}

static const char *battery_symbol(int percent)
{
    if (percent >= 90) return LV_SYMBOL_BATTERY_FULL;
    if (percent >= 65) return LV_SYMBOL_BATTERY_3;
    if (percent >= 40) return LV_SYMBOL_BATTERY_2;
    if (percent >= LOW_PERCENT) return LV_SYMBOL_BATTERY_1;
    return LV_SYMBOL_BATTERY_EMPTY;
}

static void update(bool force_power)
{
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    lv_label_set_text_fmt(s_time, "%02d:%02d", tm.tm_hour, tm.tm_min);

    if (ble_time_connected()) {
        lv_obj_remove_flag(s_bt, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(s_bt, LV_OBJ_FLAG_HIDDEN);
    }

    wifi_mgr_state_t ws = wifi_mgr_state();
    if (ws == WIFI_MGR_OFF || ws == WIFI_MGR_NO_CONFIG) {
        lv_obj_add_flag(s_wifi, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_remove_flag(s_wifi, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_text_color(s_wifi, lv_color_hex(
            ws == WIFI_MGR_CONNECTED ? GREEN : ws == WIFI_MGR_FAILED ? RED : GREY), 0);
    }

    if (force_power || !s_have_power || lv_tick_elaps(s_power_tick) >= BATTERY_MS) {
        s_power_tick = lv_tick_get();
        power_read(&s_power);
        s_have_power = s_power.ok;
    }
    if (!s_have_power || !s_power.battery_present) {
        /* No battery (USB only) or no answer from the PMU. */
        lv_label_set_text(s_batt, s_have_power && s_power.vbus_present ? LV_SYMBOL_USB : "");
        lv_obj_set_style_text_color(s_batt, lv_color_hex(GREY), 0);
        return;
    }
    bool charging = s_power.charge == POWER_CHG_CHARGING;
    int pct = s_power.battery_percent;
    lv_label_set_text_fmt(s_batt, "%s%s %d%%", charging ? LV_SYMBOL_CHARGE " " : "",
                          battery_symbol(pct), pct);
    lv_obj_set_style_text_color(s_batt, lv_color_hex(
        charging ? YELLOW : pct < LOW_PERCENT ? RED : 0xFFFFFF), 0);
}

static bool wanted(void)
{
    return screen_power_is_on() && ui_apps_status_bar_wanted();
}

static void tick_cb(lv_timer_t *t)
{
    (void)t;
    if (!wanted()) {
        lv_obj_add_flag(s_bar, LV_OBJ_FLAG_HIDDEN);
        lv_timer_pause(s_timer);
        return;
    }
    update(false);
}

void status_bar_create(void)
{
    if (s_bar) return;
    s_bar = lv_obj_create(lv_screen_active());
    lv_obj_remove_style_all(s_bar);
    lv_obj_set_size(s_bar, LV_PCT(100), UI_STATUS_H);
    lv_obj_align(s_bar, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_set_style_bg_color(s_bar, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_bar, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_top(s_bar, 6, 0);
    lv_obj_set_style_pad_column(s_bar, 12, 0);
    lv_obj_set_style_text_color(s_bar, lv_color_white(), 0);
    lv_obj_set_flex_flow(s_bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(s_bar, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_remove_flag(s_bar, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(s_bar, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_bar, LV_OBJ_FLAG_HIDDEN);

    s_bt = label(s_bar, &watch_font_20);
    lv_label_set_text(s_bt, LV_SYMBOL_BLUETOOTH);
    lv_obj_set_style_text_color(s_bt, lv_color_hex(BLUE), 0);
    s_wifi = label(s_bar, &watch_font_20);
    lv_label_set_text(s_wifi, LV_SYMBOL_WIFI);
    s_time = label(s_bar, &watch_font_24);
    s_batt = label(s_bar, &watch_font_20);

    s_timer = lv_timer_create(tick_cb, TICK_MS, NULL);
    lv_timer_pause(s_timer);
}

void status_bar_hide(void)
{
    if (!s_bar) return;
    lv_obj_add_flag(s_bar, LV_OBJ_FLAG_HIDDEN);
    lv_timer_pause(s_timer);
}

void status_bar_raise(void)
{
    if (!s_bar) return;
    if (!ui_apps_status_bar_wanted()) {
        status_bar_hide();
        return;
    }
    update(!s_have_power);
    lv_obj_remove_flag(s_bar, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(s_bar);
    lv_timer_resume(s_timer);
}
