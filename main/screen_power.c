/*
 * Screen power management: display off after inactivity, wake on touch,
 * wrist raise or BLE pairing request.
 *
 * A wrist raise is a glance: the screen goes dark again after the short
 * CONFIG_WATCH_GLANCE_TIMEOUT_S unless it is touched, which switches to
 * the normal timeout. Turning the wrist away turns it off at once, except
 * right after a touch (the watch may be held at an odd angle).
 *
 * All panel access happens from an LVGL timer, i.e. in the LVGL task, so it
 * never races with an ongoing flush. Inactivity is LVGL's own counter, which
 * is reset by any touch. Other tasks request a wake via screen_power_wake().
 */

#include "screen_power.h"

#include <stdatomic.h>

#include "esp_log.h"
#include "bsp/esp-bsp.h"

#include "power.h"

static const char *TAG = "screen_power";

#define GLANCE_TIMEOUT_MS (CONFIG_WATCH_GLANCE_TIMEOUT_S * 1000U)
#define TOUCH_HOLD_MS     2000U   /* no turn-away sleep this soon after a touch */

static atomic_bool s_screen_on = true;
static atomic_bool s_wake_req = false;
static atomic_bool s_sleep_req = false;
static atomic_bool s_glance_req = false;
static atomic_bool s_away_req = false;
static atomic_bool s_hold = false;
static uint32_t s_timeout_ms = CONFIG_WATCH_SCREEN_TIMEOUT_S * 1000U;
static bool s_glance = false;     /* woken by a raise, not touched since */
static uint32_t s_wake_tick = 0;
static screen_off_mode_t s_mode = SCREEN_OFF_ALWAYS;
static bool s_on_usb = false;
static uint32_t s_usb_tick = 0;

static void set_on(bool on)
{
    if (on) {
        bsp_display_backlight_on();
        ESP_LOGI(TAG, "screen on");
    } else {
        bsp_display_backlight_off();
        ESP_LOGI(TAG, "screen off");
    }
    atomic_store(&s_screen_on, on);
}

static void power_timer_cb(lv_timer_t *t)
{
    LV_UNUSED(t);
    bool on = atomic_load(&s_screen_on);

    if (atomic_exchange(&s_sleep_req, false)) {
        if (on) {
            set_on(false);
        }
        return;
    }

    if (atomic_exchange(&s_wake_req, false)) {
        lv_display_trigger_activity(NULL);
        s_wake_tick = lv_tick_get();
        s_glance = false;
        if (!on) {
            set_on(true);
        }
        return;
    }

    if (atomic_exchange(&s_glance_req, false)) {
        if (!on) {
            lv_display_trigger_activity(NULL);
            s_wake_tick = lv_tick_get();
            s_glance = true;
            set_on(true);
        }
        return;
    }

    /* The first touch after a glance makes it a normal session. */
    uint32_t inactive = lv_display_get_inactive_time(NULL);
    if (s_glance && lv_tick_elaps(s_wake_tick) > inactive + 50) {
        s_glance = false;
    }
    bool away = atomic_exchange(&s_away_req, false);

    /* USB power is checked every few seconds (one I2C read). */
    if (s_mode == SCREEN_OFF_ON_BATTERY && lv_tick_elaps(s_usb_tick) > 3000) {
        s_usb_tick = lv_tick_get();
        power_status_t p;
        power_read(&p);
        s_on_usb = p.vbus_present;
    }
    bool may_sleep = s_mode == SCREEN_OFF_ALWAYS || (s_mode == SCREEN_OFF_ON_BATTERY && !s_on_usb);
    if (!may_sleep || atomic_load(&s_hold)) {
        return;
    }

    if (!on) {
        return;
    }
    /* An untouched glance goes at once; after a touch, wait a little. */
    if (away && (s_glance || inactive > TOUCH_HOLD_MS)) {
        ESP_LOGI(TAG, "wrist turned away");
        set_on(false);
        return;
    }
    /* Grace period after a wake so a stale inactivity value can't
     * immediately turn the screen off again. */
    uint32_t timeout = s_glance ? GLANCE_TIMEOUT_MS : s_timeout_ms;
    if (lv_tick_elaps(s_wake_tick) > 1000 && inactive > timeout) {
        set_on(false);
    }
}

/* A touch while the screen is dark only wakes it; it must not also press
 * whatever happens to be under the finger. */
static void indev_cb(lv_event_t *e)
{
    if (!atomic_load(&s_screen_on)) {
        lv_indev_t *indev = (lv_indev_t *)lv_event_get_current_target(e);
        lv_indev_stop_processing(indev);
        lv_indev_wait_release(indev);
        s_wake_tick = lv_tick_get();
        s_glance = false;
        set_on(true);
    }
}

void screen_power_init(void)
{
    static bool inited = false;
    if (inited) {
        return;
    }
    inited = true;
    s_wake_tick = lv_tick_get();
    lv_timer_create(power_timer_cb, 100, NULL);

    lv_indev_t *indev = bsp_display_get_input_dev();
    if (indev) {
        lv_indev_add_event_cb(indev, indev_cb, LV_EVENT_PRESSED, NULL);
    }
}

void screen_power_sleep(void)
{
    atomic_store(&s_sleep_req, true);
}

void screen_power_set_mode(screen_off_mode_t mode)
{
    s_mode = mode;
    s_usb_tick = 0;
}

screen_off_mode_t screen_power_mode(void)
{
    return s_mode;
}

void screen_power_wake(void)
{
    atomic_store(&s_wake_req, true);
}

void screen_power_set_timeout(int seconds)
{
    s_timeout_ms = (uint32_t)seconds * 1000U;
}

int screen_power_timeout(void)
{
    return (int)(s_timeout_ms / 1000U);
}

void screen_power_hold(bool hold)
{
    atomic_store(&s_hold, hold);
}

void screen_power_glance(void)
{
    atomic_store(&s_glance_req, true);
}

void screen_power_turned_away(void)
{
    atomic_store(&s_away_req, true);
}

bool screen_power_is_on(void)
{
    return atomic_load(&s_screen_on);
}
