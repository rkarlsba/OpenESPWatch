/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * Debug app: live readout of everything useful when developing on the
 * watch, in scrollable sections. Long press opens its settings (keep the
 * screen on). Swipe up/down to scroll, right to go back. The same data is
 * readable from the phone app (diag.c, BLE characteristic 7a3f0007).
 */

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "esp_heap_caps.h"
#include "sdkconfig.h"

#include "battstats.h"
#include "diag.h"
#include "screen_power.h"
#include "steps.h"
#include "settings.h"
#include "ui_apps.h"
#include "ui_icons.h"
#include "watch_fonts.h"

#define KEY_KEEP_ON "dbg_keepon"

enum { SEC_TIME, SEC_POWER, SEC_MOTION, SEC_RADIO, SEC_SYSTEM, SEC_COUNT };

static const i18n_str_t s_titles[SEC_COUNT] = {
    S_DBG_SEC_TIME, S_DBG_SEC_POWER, S_DBG_SEC_MOTION, S_DBG_SEC_RADIO, S_DBG_SEC_SYSTEM,
};

static lv_obj_t *s_body[SEC_COUNT];
static lv_obj_t *s_popup = NULL;
static lv_timer_t *s_timer = NULL;
static bool s_keep_on = true;

typedef struct {
    char buf[1024];
    size_t n;
} text_t;

static void add(text_t *t, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void add(text_t *t, const char *fmt, ...)
{
    if (t->n >= sizeof(t->buf)) {
        return;
    }
    va_list ap;
    va_start(ap, fmt);
    int w = vsnprintf(t->buf + t->n, sizeof(t->buf) - t->n, fmt, ap);
    va_end(ap);
    if (w > 0) {
        t->n += w;
    }
}

static void set(int sec, text_t *t)
{
    if (t->n > 0 && t->n < sizeof(t->buf) && t->buf[t->n - 1] == '\n') {
        t->buf[--t->n] = '\0';
    }
    lv_label_set_text(s_body[sec], t->buf);
}

/* "45 s", "12 min", "3 h 5 min" */
static void fmt_ago(char *out, size_t len, int32_t s)
{
    if (s < 60) {
        snprintf(out, len, "%ld s", (long)s);
    } else if (s < 3600) {
        snprintf(out, len, "%ld min", (long)(s / 60));
    } else {
        snprintf(out, len, "%ld h %ld min", (long)(s / 3600), (long)(s / 60 % 60));
    }
}

static const char *wifi_state_text(const diag_t *d)
{
    switch (d->wifi_state) {
    case WIFI_MGR_CONNECTING: return tr(S_WIFI_CONNECTING);
    case WIFI_MGR_CONNECTED:  return tr(d->wifi_ntp ? S_WIFI_SYNCED : S_WIFI_CONNECTED);
    case WIFI_MGR_NO_CONFIG:  return tr(S_WIFI_NO_CONFIG);
    case WIFI_MGR_FAILED:     return tr(S_WIFI_FAILED);
    default:                  return tr(S_WIFI_OFF);
    }
}

static void refresh(lv_timer_t *tm)
{
    (void)tm;
    static diag_t d;
    diag_collect(&d);
    static text_t t;   /* static: too big for the LVGL task stack */

    /* Clock */
    t.n = 0;
    struct tm lt;
    localtime_r(&d.now, &lt);
    add(&t, "%s: %04d-%02d-%02d %02d:%02d:%02d\n", tr(S_DBG_TIME), lt.tm_year + 1900,
        lt.tm_mon + 1, lt.tm_mday, lt.tm_hour, lt.tm_min, lt.tm_sec);
    if (d.rtc_ok) {
        add(&t, "RTC: %02d:%02d:%02d UTC\n", d.rtc.tm_hour, d.rtc.tm_min, d.rtc.tm_sec);
    } else {
        add(&t, "RTC: –\n");
    }
    add(&t, "%s: %lldd %02lld:%02lld:%02lld", tr(S_DBG_UPTIME), d.uptime_s / 86400,
        d.uptime_s / 3600 % 24, d.uptime_s / 60 % 60, d.uptime_s % 60);
    set(SEC_TIME, &t);

    /* Power */
    t.n = 0;
    const power_status_t *p = &d.power;
    if (!p->ok) {
        add(&t, "%s: –\n", tr(S_DBG_BATTERY));
    } else if (!p->battery_present) {
        add(&t, "%s: %s\n", tr(S_DBG_BATTERY), tr(S_DBG_NO_BATTERY));
    } else {
        i18n_str_t c = p->charge == POWER_CHG_CHARGING ? S_DBG_CHARGING :
                       p->charge == POWER_CHG_DISCHARGING ? S_DBG_DISCHARGING : S_DBG_IDLE;
        add(&t, "%s: %d %% · %d mV\n  %s\n", tr(S_DBG_BATTERY), p->battery_percent, p->battery_mv, tr(c));
    }
    if (p->ok) {
        add(&t, "USB: %s %d mV\n", p->vbus_present ? LV_SYMBOL_OK : "–", p->vbus_mv);
        add(&t, "%s: %.1f °C", tr(S_DBG_TEMP), p->die_temp_c);
    }
    /* Battery used per radio state (battstats.c), once there is an hour. */
    battstats_use_t use[BATTSTATS_COUNT];
    battstats_summary(use);
    const char *names[BATTSTATS_COUNT] = { tr(S_FLIGHT_MODE), "Bluetooth", "Wi-Fi" };
    for (int c = 0; c < BATTSTATS_COUNT; c++) {
        if (use[c].hours < 1.0f) continue;
        add(&t, "\n%s: %.1f %%/h (%.0f h)", names[c], use[c].percent_per_hour, use[c].hours);
    }
    /* Why the screen came on lately, to find wakes nobody asked for. */
    static const i18n_str_t why[SCREEN_WHY_COUNT] = {
        S_DBG_WHY_START, S_DBG_WHY_TOUCH, S_DBG_WHY_WRIST, S_DBG_WHY_BOOT,
        S_DBG_WHY_PWR, S_DBG_WHY_ALARM, S_DBG_WHY_PHONE, S_DBG_WHY_PAIRING,
        S_DBG_SEC_MOTION, S_DBG_WHY_BOOT, S_DBG_WHY_ALARM, S_DBG_WHY_CRASH,
    };
    /* Where the time goes: light sleep vs. awake, and what keeps it up. */
    static char pm[256];
    if (diag_pm_summary(pm, sizeof(pm))) {
        for (char *c = pm; *c; c++) if (*c == '=') *c = ':';
        add(&t, "\n%s", pm);
        if (t.n && t.buf[t.n - 1] == '\n') t.buf[--t.n] = '\0';
    }
    screen_wake_t w[8];
    int nw = screen_power_wakes(w, 8);
    if (nw) add(&t, "\n%s:", tr(S_DBG_WAKES));
    for (int i = 0; i < nw; i++) {
        time_t when = (time_t)w[i].when;
        struct tm wt;
        localtime_r(&when, &wt);
        /* Out of deep sleep: "Deep sleep: <what woke it>". */
        bool ds = w[i].why >= SCREEN_WHY_DS_MOTION && w[i].why <= SCREEN_WHY_DS_ALARM;
        char what[64];
        snprintf(what, sizeof(what), "%s%s%s", ds ? tr(S_DEEP_SLEEP) : "", ds ? ": " : "", tr(why[w[i].why]));
        if (wt.tm_year + 1900 < 2024) add(&t, "\n  --:--:--  %s", what);
        else add(&t, "\n  %02d:%02d:%02d  %s", wt.tm_hour, wt.tm_min, wt.tm_sec, what);
    }
    set(SEC_POWER, &t);

    /* Motion */
    t.n = 0;
    if (d.imu_ok) {
        add(&t, "x %+.2f  y %+.2f  z %+.2f g\n", d.imu.x, d.imu.y, d.imu.z);
        add(&t, "%s: %lu\n", tr(S_DBG_WRIST), (unsigned long)d.imu.raises);
        add(&t, tr(S_STEPS_FMT), (unsigned long)steps_today());
        add(&t, " (%lu)\n", (unsigned long)steps_yesterday());
        if (d.imu.facing || d.imu.armed) {
            add(&t, "%s%s%s\n", d.imu.facing ? tr(S_DBG_FACING) : "",
                d.imu.facing && d.imu.armed ? " · " : "", d.imu.armed ? tr(S_DBG_ARMED) : "");
        }
        add(&t, "%lu %s\nWoM: %lu× · %u %%", (unsigned long)d.imu.samples, tr(S_DBG_SAMPLES),
            (unsigned long)d.imu.wom_count, (unsigned)d.imu.wom_pct);
    } else {
        add(&t, "%s: –", tr(S_DBG_ACCEL));
    }
    set(SEC_MOTION, &t);

    /* Radio */
    t.n = 0;
    add(&t, "%s\n", wifi_state_text(&d));
    if (d.wifi_ssid[0]) {
        add(&t, "  %s\n", d.wifi_ssid);
    }
    if (d.wifi_ip[0]) {
        add(&t, "  %s", d.wifi_ip);
        if (d.wifi_rssi) {
            add(&t, " · %d dBm · ch %d", d.wifi_rssi, d.wifi_channel);
        }
        add(&t, "\n");
    }
    add(&t, "%s\n", tr(d.ble.connected ? S_BLE_CONNECTED : S_BLE_WAITING));
    if (!d.ble.connected) {
        if (d.ble.last_contact_s >= 0) {
            char ago[24];
            fmt_ago(ago, sizeof(ago), d.ble.last_contact_s);
            add(&t, "  ");
            add(&t, tr(S_DBG_LAST_CONTACT), ago);
            add(&t, "\n");
        } else {
            add(&t, "  %s\n", tr(S_DBG_NEVER));
        }
    }
    add(&t, "  ");
    add(&t, tr(S_DBG_PAIRED), d.ble.bonds);
    add(&t, "\n  %s", d.ble.name);
    set(SEC_RADIO, &t);

    /* System */
    t.n = 0;
    add(&t, "%s: %lu / %lu kB\n  min %lu kB · max %lu kB\n", tr(S_DBG_MEMORY),
        (unsigned long)(d.heap_free / 1024), (unsigned long)(d.heap_total / 1024),
        (unsigned long)(d.heap_min / 1024), (unsigned long)(d.heap_largest / 1024));
#if CONFIG_SPIRAM
    add(&t, "PSRAM: %lu / %lu kB\n", (unsigned long)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024),
        (unsigned long)(heap_caps_get_total_size(MALLOC_CAP_SPIRAM) / 1024));
#elif CONFIG_IDF_TARGET_ESP32C6
    add(&t, "%s\n", tr(S_DBG_PSRAM));
#else
    add(&t, "PSRAM: %s\n", tr(S_LOG_OFF));   /* on the board, not enabled */
#endif
    lv_indev_t *indev = lv_indev_get_next(NULL);
    if (indev) {
        lv_point_t pt;
        lv_indev_get_point(indev, &pt);
        add(&t, "%s: %d, %d%s\n", tr(S_DBG_TOUCH), (int)pt.x, (int)pt.y,
            lv_indev_get_state(indev) == LV_INDEV_STATE_PRESSED ? " " LV_SYMBOL_OK : "");
    }
    add(&t, "%s: %s\n  %s\n  %s · IDF %s", tr(S_DBG_FIRMWARE), d.fw_version, d.fw_built,
        d.fw_git, d.idf_version);
    set(SEC_SYSTEM, &t);

    if (s_keep_on) {
        lv_display_trigger_activity(NULL);
    }
}

/* --- Settings popup (long press) --- */

static void close_popup(void)
{
    if (s_popup) {
        lv_obj_delete_async(s_popup);
        s_popup = NULL;
    }
}

static void backdrop_cb(lv_event_t *e)
{
    if (lv_event_get_target(e) == lv_event_get_current_target(e)) {
        close_popup();
    }
}

static void keep_on_cb(lv_event_t *e)
{
    lv_obj_t *sw = lv_event_get_target(e);
    s_keep_on = lv_obj_has_state(sw, LV_STATE_CHECKED);
    settings_set_bool(KEY_KEEP_ON, s_keep_on);
}

static void long_press_cb(lv_event_t *e)
{
    (void)e;
    if (s_popup) {
        return;
    }
    s_popup = lv_obj_create(lv_screen_active());
    lv_obj_remove_style_all(s_popup);
    lv_obj_set_size(s_popup, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(s_popup, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_popup, LV_OPA_80, 0);
    lv_obj_add_flag(s_popup, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_popup, backdrop_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *box = lv_obj_create(s_popup);
    lv_obj_set_size(box, 350, LV_SIZE_CONTENT);
    lv_obj_center(box);
    lv_obj_set_style_bg_color(box, lv_color_hex(0x16161C), 0);
    lv_obj_set_style_border_color(box, lv_color_hex(0x404048), 0);
    lv_obj_set_style_pad_all(box, 18, 0);
    lv_obj_set_style_pad_row(box, 16, 0);
    lv_obj_set_style_text_font(box, &watch_font_24, 0);
    lv_obj_set_style_text_color(box, lv_color_white(), 0);
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
    lv_obj_remove_flag(box, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = lv_label_create(box);
    lv_obj_set_style_text_font(title, &watch_font_32, 0);
    lv_label_set_text(title, tr(S_SETTINGS));

    lv_obj_t *row = lv_obj_create(box);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t *lbl = lv_label_create(row);
    lv_label_set_text(lbl, tr(S_DBG_KEEP_ON));
    lv_obj_set_flex_grow(lbl, 1);
    lv_label_set_long_mode(lbl, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_t *sw = lv_switch_create(row);
    lv_obj_set_size(sw, 72, 40);
    if (s_keep_on) {
        lv_obj_add_state(sw, LV_STATE_CHECKED);
    }
    lv_obj_add_event_cb(sw, keep_on_cb, LV_EVENT_VALUE_CHANGED, NULL);
}

/* While the popup is open, swipes must not navigate away underneath it. */
static bool dbg_gesture(lv_dir_t dir)
{
    (void)dir;
    return s_popup != NULL;
}

static void dbg_open(lv_obj_t *root)
{
    s_keep_on = settings_get_bool(KEY_KEEP_ON, true);

    /* Vertical scrolling only, so horizontal swipes still navigate. */
    lv_obj_add_flag(root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(root, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(root, LV_SCROLLBAR_MODE_ACTIVE);
    lv_obj_set_style_pad_hor(root, UI_PAD_HOR, 0);
    lv_obj_set_style_pad_top(root, UI_APP_TOP, 0);
    lv_obj_set_style_pad_bottom(root, UI_PAD_BOTTOM, 0);
    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(root, 6, 0);
    lv_obj_add_event_cb(root, long_press_cb, LV_EVENT_LONG_PRESSED, NULL);

    lv_obj_t *title = lv_label_create(root);
    lv_obj_set_style_text_font(title, &watch_font_32, 0);
    lv_label_set_text(title, tr(S_APP_DEBUG));

    lv_obj_t *hint = lv_label_create(root);
    lv_obj_set_style_text_font(hint, &watch_font_20, 0);
    lv_obj_set_style_text_color(hint, lv_color_hex(0x9090A0), 0);
    lv_obj_set_width(hint, LV_PCT(100));
    lv_label_set_long_mode(hint, LV_LABEL_LONG_MODE_WRAP);
    lv_label_set_text(hint, tr(S_DBG_HOLD_SETTINGS));

    for (int i = 0; i < SEC_COUNT; i++) {
        lv_obj_t *h = lv_label_create(root);
        lv_obj_set_style_text_font(h, &watch_font_24, 0);
        lv_obj_set_style_text_color(h, lv_color_hex(0x4DB6AC), 0);
        lv_obj_set_style_pad_top(h, 12, 0);
        lv_label_set_text(h, tr(s_titles[i]));

        s_body[i] = lv_label_create(root);
        lv_obj_set_style_text_font(s_body[i], &watch_font_20, 0);
        lv_obj_set_width(s_body[i], LV_PCT(100));
        lv_label_set_long_mode(s_body[i], LV_LABEL_LONG_MODE_WRAP);
    }

    refresh(NULL);
    s_timer = lv_timer_create(refresh, 250, NULL);
}

static void dbg_close(void)
{
    if (s_timer) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
    if (s_popup) {
        lv_obj_delete(s_popup);
        s_popup = NULL;
    }
    memset(s_body, 0, sizeof(s_body));
}

const watch_app_t app_debug = {
    .name = S_APP_DEBUG,
    .icon = ui_icon_app_debug,
    .open = dbg_open,
    .close = dbg_close,
    .gesture = dbg_gesture,
};
