/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * Settings app: Bluetooth status, Wi-Fi, watch face, dial colour, language, screen-off
 * mode and units. Every row with more than two options opens a chooser.
 * Wi-Fi: tap picks the mode (off / always on / periodic sync), long press
 * opens the network list. Swipe left to go back, as in every app.
 */

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "ble_time.h"
#include "flight_mode.h"
#include "vibrate.h"
#include "night_sleep.h"
#include "faces/face.h"
#include "i18n.h"
#include "logsink.h"
#include "screen_power.h"
#include "settings.h"
#include "ui_apps.h"
#include "ui_chooser.h"
#include "ui_color.h"
#include "ui_icons.h"
#include "units.h"
#include "watch_face.h"
#include "watch_fonts.h"
#include "wifi_mgr.h"
#include "wifi_setup_ui.h"

static lv_obj_t *s_root = NULL;
static lv_obj_t *s_title, *s_lbl_ble, *s_lbl_flight, *s_lbl_vibrate, *s_lbl_night, *s_lbl_wifi, *s_lbl_wifi_hint;
static lv_obj_t *s_lbl_face, *s_lbl_palette, *s_lbl_lang, *s_lbl_scr, *s_lbl_units, *s_lbl_scr_to;
static lv_obj_t *s_lbl_log, *s_kb_box, *s_kb_ta;
static const i18n_str_t s_log_modes[LOG_TO_COUNT] = { S_LOG_OFF, S_LOG_SERIAL, S_LOG_SYSLOG, S_LOG_BOTH };
static const int s_timeouts[] = SCREEN_TIMEOUTS;
static const int s_levels[] = SCREEN_BRIGHTNESS_LEVELS;
#define NLEVELS (int)(sizeof(s_levels) / sizeof(s_levels[0]))
static lv_obj_t *s_lbl_bright;
#define NTIMEOUTS (int)(sizeof(s_timeouts) / sizeof(s_timeouts[0]))
static lv_timer_t *s_timer = NULL;

static const i18n_str_t s_scr_modes[SCREEN_OFF_MODE_COUNT] = { S_SCR_ALWAYS, S_SCR_BATTERY, S_SCR_NEVER };
static const i18n_str_t s_wifi_modes[WIFI_MGR_MODE_COUNT] = { S_WIFI_MODE_OFF, S_WIFI_MODE_ON, S_WIFI_MODE_PERIODIC };
static const i18n_str_t s_unit_names[UNITS_COUNT] = { S_UNITS_AUTO, S_UNITS_METRIC, S_UNITS_UK, S_UNITS_US };

/* Only touch labels whose text changed, so scrolling long texts keep going. */
static void set_text(lv_obj_t *l, const char *fmt, ...)
{
    char buf[128];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (strcmp(lv_label_get_text(l), buf) != 0) {
        lv_label_set_text(l, buf);
    }
}

static void refresh(void)
{
    if (!s_root) {
        return;
    }
    i18n_str_t w;
    switch (wifi_mgr_state()) {
    case WIFI_MGR_CONNECTING: w = S_WIFI_CONNECTING; break;
    case WIFI_MGR_CONNECTED:  w = wifi_mgr_ntp_synced() ? S_WIFI_SYNCED : S_WIFI_CONNECTED; break;
    case WIFI_MGR_NO_CONFIG:  w = S_WIFI_NO_CONFIG; break;
    case WIFI_MGR_FAILED:     w = S_WIFI_FAILED; break;
    default:                  w = S_WIFI_OFF; break;
    }
    set_text(s_title, "%s", tr(S_SETTINGS));
    set_text(s_lbl_wifi, "%s", tr(w));
    char mode[64];
    snprintf(mode, sizeof(mode), tr(S_WIFI_MODE_FMT), tr(s_wifi_modes[wifi_mgr_mode()]));
    set_text(s_lbl_wifi_hint, "%s\n%s", mode, tr(S_HOLD_FOR_NETWORKS));
    set_text(s_lbl_flight, "%s: %s", tr(S_FLIGHT_MODE), tr(flight_mode_on() ? S_YES : S_NO));
    if (s_lbl_vibrate) set_text(s_lbl_vibrate, "%s: %s", tr(S_VIBRATION), tr(vibrate_enabled() ? S_YES : S_NO));
    if (s_lbl_night) {
        int from, to;
        night_sleep_window(&from, &to);
        deep_sleep_mode_t m = night_sleep_mode();
        if (m == DEEP_SLEEP_NIGHT) {
            set_text(s_lbl_night, "%s: %s %02d–%02d", tr(S_DEEP_SLEEP), tr(S_DS_NIGHT), from, to);
        } else {
            set_text(s_lbl_night, "%s: %s", tr(S_DEEP_SLEEP), tr(m == DEEP_SLEEP_ALWAYS ? S_DS_ALWAYS : S_LOG_OFF));
        }
    }
    set_text(s_lbl_ble, "%s", tr(!ble_time_enabled() ? S_BLE_OFF
                                 : ble_time_connected() ? S_BLE_CONNECTED : S_BLE_WAITING));
    set_text(s_lbl_face, tr(S_FACE_FMT), watch_face_name(watch_face_find(settings_face())));
    set_text(s_lbl_palette, "%s: %s · %s: %s", tr(S_COLOR_DIAL), face_color_name(settings_palette()),
             tr(S_COLOR_HANDS), face_color_name(settings_hand_color()));
    set_text(s_lbl_scr, tr(S_SCREEN_OFF_FMT), tr(s_scr_modes[screen_power_mode()]));
    set_text(s_lbl_units, tr(S_UNITS_FMT), units_summary());
    set_text(s_lbl_scr_to, "%s: %d s", tr(S_SCREEN_TIMEOUT), screen_power_timeout());
    set_text(s_lbl_bright, "%s: %d %%", tr(S_BRIGHTNESS), screen_power_brightness());
    if (logsink_mode() & LOG_TO_SYSLOG) {
        set_text(s_lbl_log, "%s: %s → %s", tr(S_LOG), tr(s_log_modes[logsink_mode()]),
                 logsink_server()[0] ? logsink_server() : "?");
    } else {
        set_text(s_lbl_log, "%s: %s", tr(S_LOG), tr(s_log_modes[logsink_mode()]));
    }
    int li = i18n_lang_find(settings_lang());
    if (li == 0) {
        set_text(s_lbl_lang, "%s: %s", tr(S_LANGUAGE), i18n_lang_native_name(li));
    } else {
        /* Keep "Language" visible so a wrong choice can be undone. */
        set_text(s_lbl_lang, "%s / Language: %s", tr(S_LANGUAGE), i18n_lang_native_name(li));
    }
}

static void timer_cb(lv_timer_t *t)
{
    (void)t;
    refresh();
}

/* Language */
static const void *lang_icon(int i) { return ui_icon_flag(i18n_lang_code(i)); }
static void lang_pick(int i) { settings_set_lang(i18n_lang_code(i)); refresh(); }

static void lang_click_cb(lv_event_t *e)
{
    (void)e;
    ui_chooser_show(tr(S_LANGUAGE), i18n_lang_count(), i18n_lang_native_name, lang_icon,
                    i18n_lang_find(settings_lang()), lang_pick);
}

/* Watch face */
static void face_pick(int i) { settings_set_face(watch_face_id(i)); refresh(); }

static void face_click_cb(lv_event_t *e)
{
    (void)e;
    ui_chooser_show(tr(S_WATCH_FACE), watch_face_count(), watch_face_name, NULL,
                    watch_face_find(settings_face()), face_pick);
}

/* Dial colour of the textured faces */
static void palette_click_cb(lv_event_t *e)
{
    (void)e;
    ui_color_choose();
}

/* Units */
static const char *units_label(int i) { return tr(s_unit_names[i]); }
static void units_pick(int i) { units_set((units_t)i); refresh(); }

static void units_click_cb(lv_event_t *e)
{
    (void)e;
    ui_chooser_show(tr(S_UNITS), UNITS_COUNT, units_label, NULL, units_setting(), units_pick);
}

/* Screen off: always / on battery only / never */
static const char *scr_label(int i) { return tr(s_scr_modes[i]); }

static void scr_pick(int i)
{
    uint8_t m = (uint8_t)i;
    screen_power_set_mode(m);
    settings_set_blob("scr_off", &m, 1);
    refresh();
}

static void scr_click_cb(lv_event_t *e)
{
    (void)e;
    ui_chooser_show(tr(S_SCREEN_OFF), SCREEN_OFF_MODE_COUNT, scr_label, NULL, screen_power_mode(), scr_pick);
}

/* Logging: tap for where, hold for the syslog server. */
static const char *log_label(int i) { return tr(s_log_modes[i]); }

static void log_pick(int i)
{
    logsink_set_mode(i);
    refresh();
}

static void log_click_cb(lv_event_t *e)
{
    (void)e;
    ui_chooser_show(tr(S_LOG), LOG_TO_COUNT, log_label, NULL, logsink_mode(), log_pick);
}

static void kb_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) == LV_EVENT_READY) {
        logsink_set_server(lv_textarea_get_text(s_kb_ta));
    }
    lv_obj_delete_async(s_kb_box);
    s_kb_box = NULL;
    refresh();
}

static void log_hold_cb(lv_event_t *e)
{
    (void)e;
    s_kb_box = lv_obj_create(lv_layer_top());
    lv_obj_set_size(s_kb_box, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(s_kb_box, lv_color_black(), 0);
    lv_obj_set_style_border_width(s_kb_box, 0, 0);
    lv_obj_set_style_radius(s_kb_box, 0, 0);
    lv_obj_set_style_pad_all(s_kb_box, 14, 0);
    lv_obj_set_style_pad_top(s_kb_box, 50, 0);
    lv_obj_set_flex_flow(s_kb_box, LV_FLEX_FLOW_COLUMN);
    lv_obj_remove_flag(s_kb_box, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *t = lv_label_create(s_kb_box);
    lv_obj_set_style_text_color(t, lv_color_hex(0x9090A0), 0);
    lv_label_set_text(t, tr(S_LOG_SERVER));
    s_kb_ta = lv_textarea_create(s_kb_box);
    lv_textarea_set_one_line(s_kb_ta, true);
    lv_textarea_set_text(s_kb_ta, logsink_server());
    lv_textarea_set_placeholder_text(s_kb_ta, "192.168.1.10:514");
    lv_obj_set_width(s_kb_ta, LV_PCT(100));
    lv_obj_add_state(s_kb_ta, LV_STATE_FOCUSED);
    lv_obj_t *kb = lv_keyboard_create(s_kb_box);
    lv_obj_set_size(kb, LV_PCT(100), 240);
    lv_keyboard_set_textarea(kb, s_kb_ta);
    lv_obj_add_event_cb(kb, kb_cb, LV_EVENT_READY, NULL);
    lv_obj_add_event_cb(kb, kb_cb, LV_EVENT_CANCEL, NULL);
}

/* Brightness: applied at once, so the choice can be judged. */
static const char *bright_label(int i)
{
    static char buf[8];
    snprintf(buf, sizeof(buf), "%d %%", s_levels[i]);
    return buf;
}

static void bright_pick(int i)
{
    uint8_t b = (uint8_t)s_levels[i];
    screen_power_set_brightness(b);
    settings_set_blob(SCREEN_BRIGHTNESS_KEY, &b, 1);
    refresh();
}

static void bright_click_cb(lv_event_t *e)
{
    (void)e;
    int cur = NLEVELS - 1;
    for (int i = 0; i < NLEVELS; i++) {
        if (s_levels[i] == screen_power_brightness()) cur = i;
    }
    ui_chooser_show(tr(S_BRIGHTNESS), NLEVELS, bright_label, NULL, cur, bright_pick);
}

/* Screen timeout */
static const char *to_label(int i)
{
    static char buf[8];
    snprintf(buf, sizeof(buf), "%d s", s_timeouts[i]);
    return buf;
}

static void to_pick(int i)
{
    uint8_t s = (uint8_t)s_timeouts[i];
    screen_power_set_timeout(s);
    settings_set_blob("scr_to", &s, 1);
    refresh();
}

static void to_click_cb(lv_event_t *e)
{
    (void)e;
    int cur = 0;
    for (int i = 0; i < NTIMEOUTS; i++) {
        if (s_timeouts[i] == screen_power_timeout()) cur = i;
    }
    ui_chooser_show(tr(S_SCREEN_TIMEOUT), NTIMEOUTS, to_label, NULL, cur, to_pick);
}

/* Wi-Fi */
static void open_setup(void)
{
    wifi_setup_ui_open(refresh);
}

static const char *wifi_label(int i) { return tr(s_wifi_modes[i]); }

static void wifi_pick(int i)
{
    char ssid[33];
    wifi_mgr_status(ssid, sizeof(ssid), NULL, 0);
    if (i != WIFI_MGR_MODE_OFF && !ssid[0]) {
        open_setup();   /* nothing to connect to yet; saving a network turns it on */
        return;
    }
    wifi_mgr_set_mode((wifi_mgr_mode_t)i);
    refresh();
}

static void wifi_event_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) == LV_EVENT_LONG_PRESSED) {
        open_setup();
        return;
    }
    ui_chooser_show(tr(S_WIFI_MODE), WIFI_MGR_MODE_COUNT, wifi_label, NULL, wifi_mgr_mode(), wifi_pick);
}

/* Two states: a tap toggles. */
static void ble_click_cb(lv_event_t *e)
{
    (void)e;
    ble_time_set_enabled(!ble_time_enabled());
    refresh();
}

/* Deep sleep: off, at night or always, then the night's hours. */
#define DS_WINDOW DEEP_SLEEP_MODE_COUNT

static const char *ds_label(int i)
{
    static char buf[48];
    int from, to;
    night_sleep_window(&from, &to);
    switch (i) {
    case DEEP_SLEEP_OFF:    return tr(S_LOG_OFF);
    case DEEP_SLEEP_NIGHT:  return tr(S_DS_NIGHT);
    case DEEP_SLEEP_ALWAYS: return tr(S_DS_ALWAYS);
    default:
        snprintf(buf, sizeof(buf), "%s: %02d–%02d", tr(S_DS_WINDOW), from, to);
        return buf;
    }
}

static const char *hour_label(int i)
{
    static char buf[8];
    snprintf(buf, sizeof(buf), "%02d:00", i);
    return buf;
}

static int s_ds_from;

static void ds_to_pick(int i)
{
    night_sleep_set_window(s_ds_from, i);
    refresh();
}

static void ds_to_open(void *arg)
{
    (void)arg;
    int from, to;
    night_sleep_window(&from, &to);
    ui_chooser_show(tr(S_DS_TO), 24, hour_label, NULL, to, ds_to_pick);
}

static void ds_from_pick(int i)
{
    s_ds_from = i;
    lv_async_call(ds_to_open, NULL);   /* after this chooser has closed */
}

static void ds_from_open(void *arg)
{
    (void)arg;
    int from, to;
    night_sleep_window(&from, &to);
    ui_chooser_show(tr(S_DS_FROM), 24, hour_label, NULL, from, ds_from_pick);
}

static void ds_pick(int i)
{
    if (i == DS_WINDOW) {
        lv_async_call(ds_from_open, NULL);
        return;
    }
    night_sleep_set_mode((deep_sleep_mode_t)i);
    refresh();
}

static void night_click_cb(lv_event_t *e)
{
    (void)e;
    ui_chooser_show(tr(S_DEEP_SLEEP), DS_WINDOW + 1, ds_label, NULL, night_sleep_mode(), ds_pick);
}

static void vibrate_click_cb(lv_event_t *e)
{
    (void)e;
    vibrate_set_enabled(!vibrate_enabled());
    refresh();
}

/* On restarts the watch without its radios; off brings them back. */
static void flight_click_cb(lv_event_t *e)
{
    (void)e;
    flight_mode_set(!flight_mode_on());
    refresh();
}

static lv_obj_t *make_button(lv_obj_t *parent, lv_event_cb_t cb)
{
    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_set_size(btn, LV_PCT(100), 64);
    lv_obj_set_style_bg_color(btn, lv_color_hex(0x2A2A2A), 0);
    lv_obj_add_event_cb(btn, cb, LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_t *lbl = lv_label_create(btn);
    lv_obj_set_width(lbl, LV_PCT(100));
    lv_label_set_long_mode(lbl, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_style_text_align(lbl, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(lbl, lv_color_white(), 0);
    lv_obj_center(lbl);
    return lbl;
}

static void settings_open(lv_obj_t *root)
{
    s_root = lv_obj_create(root);
    lv_obj_remove_style_all(s_root);
    lv_obj_set_size(s_root, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_pad_hor(s_root, UI_PAD_HOR, 0);
    lv_obj_set_style_pad_top(s_root, UI_APP_TOP, 0);
    lv_obj_set_style_pad_bottom(s_root, UI_PAD_BOTTOM, 0);
    lv_obj_set_style_pad_row(s_root, 12, 0);
    lv_obj_set_flex_flow(s_root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(s_root, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scroll_dir(s_root, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(s_root, LV_SCROLLBAR_MODE_ACTIVE);

    s_title = lv_label_create(s_root);
    lv_obj_set_style_text_font(s_title, &watch_font_32, 0);
    s_lbl_ble = make_button(s_root, ble_click_cb);
    s_lbl_flight = make_button(s_root, flight_click_cb);
    s_lbl_vibrate = vibrate_available() ? make_button(s_root, vibrate_click_cb) : NULL;
    s_lbl_night = night_sleep_available() ? make_button(s_root, night_click_cb) : NULL;

    s_lbl_wifi = make_button(s_root, wifi_event_cb);
    lv_obj_add_event_cb(lv_obj_get_parent(s_lbl_wifi), wifi_event_cb, LV_EVENT_LONG_PRESSED, NULL);
    s_lbl_wifi_hint = lv_label_create(s_root);
    lv_obj_set_style_text_font(s_lbl_wifi_hint, &watch_font_20, 0);
    lv_obj_set_style_text_align(s_lbl_wifi_hint, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(s_lbl_wifi_hint, lv_color_hex(0x9090A0), 0);

    s_lbl_face = make_button(s_root, face_click_cb);
    s_lbl_palette = make_button(s_root, palette_click_cb);
    s_lbl_lang = make_button(s_root, lang_click_cb);
    s_lbl_scr = make_button(s_root, scr_click_cb);
    s_lbl_bright = make_button(s_root, bright_click_cb);
    s_lbl_scr_to = make_button(s_root, to_click_cb);
    s_lbl_log = make_button(s_root, log_click_cb);
    lv_obj_add_event_cb(lv_obj_get_parent(s_lbl_log), log_hold_cb, LV_EVENT_LONG_PRESSED, NULL);
    s_lbl_units = make_button(s_root, units_click_cb);

    refresh();
    s_timer = lv_timer_create(timer_cb, 500, NULL);
}

static void settings_close(void)
{
    ui_chooser_close();
    if (s_timer) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
    if (s_kb_box) {
        lv_obj_delete(s_kb_box);
        s_kb_box = NULL;
    }
    s_root = NULL;   /* deleted with the app container */
    s_lbl_vibrate = NULL;
    s_lbl_night = NULL;
    wifi_setup_ui_close();
}

const watch_app_t app_settings = {
    .name = S_SETTINGS,
    .icon = ui_icon_app_settings,
    .open = settings_open,
    .close = settings_close,
};
