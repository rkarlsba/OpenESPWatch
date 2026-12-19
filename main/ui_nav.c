/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * Swipe and button navigation.
 *
 *   watch face --swipe right--> app list --tap--> app
 *   app --swipe left--> app list --swipe left--> watch face
 *
 * The apps live "to the left" of the watch face, so everything slides in
 * from the left and leaves to the left. BOOT goes home, PWR toggles the
 * screen. A touch that moved like a swipe never counts as a tap.
 */

#include "ui_nav.h"

#include <stdlib.h>

#include "esp_log.h"

#include "bsp/esp-bsp.h"
#include "display.h"

#include "buttons.h"
#include "calendar.h"
#include "screen_power.h"
#include "ui_quick.h"
#include "settings.h"
#include "pair_dialog.h"
#include "ui_apps.h"
#include "ui_chooser.h"
#include "wifi_setup_ui.h"

static const char *TAG = "ui_nav";

/* Movement (px) after which a touch is a swipe, not a tap. */
#define TAP_SLOP 24

static lv_point_t s_press_pt;

static void gesture_cb(lv_event_t *e)
{
    (void)e;
    lv_indev_t *indev = lv_indev_active();
    if (!indev || ui_chooser_is_open() || wifi_setup_ui_is_open()) {
        return;
    }
    lv_dir_t dir = lv_indev_get_gesture_dir(indev);
    if (ui_quick_is_open()) {
        if (dir == LV_DIR_TOP) ui_quick_close();
        return;
    }
    if (calendar_gesture(dir)) {
        return;
    }
    if (ui_apps_is_open() && ui_apps_gesture(dir)) {
        return;
    }
    /* Face: swipe right for messages (in from the left), left for the
     * apps and settings (in from the right), down for the brightness.
     * Back is the other way. */
    if (!ui_apps_is_open()) {
        if (dir == LV_DIR_RIGHT) ui_apps_open_side(&app_messages, -1);
        else if (dir == LV_DIR_LEFT) ui_apps_show();
        else if (dir == LV_DIR_BOTTOM) ui_quick_show();
    } else if ((dir == LV_DIR_RIGHT && ui_apps_side() > 0) || (dir == LV_DIR_LEFT && ui_apps_side() < 0)) {
        ui_apps_back();
    }
}

/* Input-device events arrive before the object's own events, so stopping
 * processing here keeps a fast swipe from also clicking the button it
 * started on. */
static void click_filter_cb(lv_event_t *e)
{
    lv_indev_t *indev = (lv_indev_t *)lv_event_get_current_target(e);
    lv_event_code_t code = lv_event_get_code(e);
    lv_point_t p;
    lv_indev_get_point(indev, &p);
    if (code == LV_EVENT_PRESSED) {
        s_press_pt = p;
        return;
    }
    bool moved = abs(p.x - s_press_pt.x) > TAP_SLOP || abs(p.y - s_press_pt.y) > TAP_SLOP;
    if (moved || lv_indev_get_gesture_dir(indev) != LV_DIR_NONE) {
        lv_indev_stop_processing(indev);
    }
}

/* BOOT, or the screen going dark: back to the watch face from anywhere. */
static void go_home(void)
{
    ui_chooser_close();
    ui_quick_close();
    wifi_setup_ui_close();
    calendar_close();
    ui_apps_close_all();
}

static void buttons_timer_cb(lv_timer_t *t)
{
    (void)t;
    /* The next wake should show the time, not whatever app was open. */
    static bool was_on = true;
    bool on = screen_power_is_on();
    if (was_on && !on) {
        go_home();
    }
    was_on = on;

    if (buttons_take_boot()) {
        ESP_LOGI(TAG, "BOOT pressed");
        pair_dialog_cancel();
        go_home();
        screen_power_wake(SCREEN_WHY_BOOT_KEY);
    }
    if (buttons_take_power()) {
        ESP_LOGI(TAG, "PWR pressed");
        if (screen_power_is_on()) {
            screen_power_sleep();
        } else {
            screen_power_wake(SCREEN_WHY_PWR_KEY);
        }
    }
}

void ui_nav_create(void)
{
    static bool created = false;
    if (created) {
        return;
    }
    created = true;
    lv_obj_add_event_cb(lv_screen_active(), gesture_cb, LV_EVENT_GESTURE, NULL);

    lv_indev_t *indev = display_get_input_dev();
    if (indev) {
        lv_indev_add_event_cb(indev, click_filter_cb, LV_EVENT_PRESSED, NULL);
        lv_indev_add_event_cb(indev, click_filter_cb, LV_EVENT_CLICKED, NULL);
        lv_indev_add_event_cb(indev, click_filter_cb, LV_EVENT_SHORT_CLICKED, NULL);
        lv_indev_add_event_cb(indev, click_filter_cb, LV_EVENT_LONG_PRESSED, NULL);
    }

    uint8_t mode = SCREEN_OFF_ALWAYS;
    size_t len = 1;
    if (settings_get_blob("scr_off", &mode, &len) && mode < SCREEN_OFF_MODE_COUNT) {
        screen_power_set_mode(mode);
    }
    uint8_t secs;
    len = 1;
    if (settings_get_blob("scr_to", &secs, &len) && secs >= 3) {
        screen_power_set_timeout(secs);
    }
    uint8_t bright;
    len = 1;
    if (settings_get_blob(SCREEN_BRIGHTNESS_KEY, &bright, &len)) {
        screen_power_set_brightness(bright);
    }
    lv_timer_create(buttons_timer_cb, 50, NULL);
    ESP_LOGI(TAG, "navigation ready");
}
