/*
 * Screen power management: display off after inactivity, wake on touch,
 * wrist raise or BLE pairing request.
 *
 * A wrist raise is a glance: the screen goes dark again after the short
 * CONFIG_WATCH_GLANCE_TIMEOUT_S unless it is touched, which switches to
 * the normal timeout. Turned away for 2 s (arm down, in a pocket) it goes
 * off, even in apps, except right after a touch (the watch may be held at
 * an odd angle). Lying still and untouched, it goes off after 5 s.
 *
 * All panel access happens from an LVGL timer, i.e. in the LVGL task, so it
 * never races with an ongoing flush. Inactivity is LVGL's own counter, which
 * is reset by any touch. Other tasks request a wake via screen_power_wake().
 */

#include "screen_power.h"

#include <stdatomic.h>
#include <string.h>
#include <time.h>

#include "esp_lcd_panel_io.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "bsp/esp-bsp.h"
#include "display.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "calendar.h"
#include "power.h"
#include "ui_apps.h"
#include "ui_chooser.h"
#include "ui_quick.h"
#include "watch_face.h"
#include "wifi_setup_ui.h"
#include "wrist_wake.h"

static const char *TAG = "screen_power";

#define GLANCE_TIMEOUT_MS (CONFIG_WATCH_GLANCE_TIMEOUT_S * 1000U)
#define TOUCH_HOLD_MS     2000U   /* no turn-away sleep this soon after a touch */
#define STILL_TIMEOUT_MS  5000U   /* untouched and lying still this long: off */
#define IDLE_REFR_MS      200U    /* redraw rate on the untouched face (5 Hz) */

static atomic_bool s_screen_on = true;
/* Time lit, for the battery statistics. */
static portMUX_TYPE s_on_mux = portMUX_INITIALIZER_UNLOCKED;
static int64_t s_on_since_us, s_on_total_us;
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
static _Atomic screen_why_t s_wake_why, s_glance_why;
static uint32_t s_refr_period = LV_DEF_REFR_PERIOD;   /* as last set here */

/* The last wakes, in RTC memory so they outlive deep sleep (the reset
 * reasons that clear it clear the log too). */
#define WAKE_LOG 8
#define WAKE_LOG_MAGIC 0x57414B45u
static RTC_NOINIT_ATTR struct {
    uint32_t magic;
    uint32_t next;
    screen_wake_t e[WAKE_LOG];
} s_log;
static portMUX_TYPE s_log_mux = portMUX_INITIALIZER_UNLOCKED;

static void log_wake(screen_why_t why)
{
    taskENTER_CRITICAL(&s_log_mux);
    if (s_log.magic != WAKE_LOG_MAGIC || s_log.next >= WAKE_LOG) {
        memset(&s_log, 0, sizeof(s_log));
        s_log.magic = WAKE_LOG_MAGIC;
    }
    s_log.e[s_log.next].when = time(NULL);
    s_log.e[s_log.next].why = why;
    s_log.next = (s_log.next + 1) % WAKE_LOG;
    taskEXIT_CRITICAL(&s_log_mux);
}

int screen_power_wakes(screen_wake_t *out, int max)
{
    int n = 0;
    taskENTER_CRITICAL(&s_log_mux);
    if (s_log.magic == WAKE_LOG_MAGIC && s_log.next < WAKE_LOG) {
        for (int i = 1; i <= WAKE_LOG && n < max; i++) {
            const screen_wake_t *w = &s_log.e[(s_log.next + WAKE_LOG - i) % WAKE_LOG];
            if (w->when == 0 || w->why >= SCREEN_WHY_COUNT) continue;
            out[n++] = *w;
        }
    }
    taskEXIT_CRITICAL(&s_log_mux);
    return n;
}

/* The panel IO handle, from esp_lvgl_port's display context (the BSP
 * keeps its own copy private). Mirrors the head of lvgl_port_display_ctx_t
 * in esp_lvgl_port 2.x. */
typedef struct {
    int disp_type;
    esp_lcd_panel_io_handle_t io_handle;
} port_disp_head_t;

static void panel_cmd(uint8_t cmd)
{
    lv_display_t *disp = lv_display_get_default();
    const port_disp_head_t *ctx = disp ? lv_display_get_driver_data(disp) : NULL;
    if (!ctx || !ctx->io_handle) return;
    /* SH8601/CO5300 QSPI command framing, as in the BSP. */
    esp_lcd_panel_io_tx_param(ctx->io_handle, (0x02 << 24) | (cmd << 8), NULL, 0);
}

/* While dark: the panel controller sleeps and LVGL draws nothing (a
 * sleeping panel ignores pixel writes, so anything drawn then would be
 * lost and the next wake would show a mix of old and new). Touch is polled
 * less often, so the CPU can sleep. On wake the panel comes out of sleep
 * first, then the whole screen is drawn, then it is switched on. */
#define OFF_TOUCH_MS 80
#define MENU_TIMEOUT_MS 10000U   /* at least this long in apps and menus */

static int s_brightness = SCREEN_BRIGHTNESS_DEFAULT;
static atomic_bool s_bright_req = false;

static void set_on(bool on)
{
    lv_display_t *disp = lv_display_get_default();
    lv_timer_t *refr = disp ? lv_display_get_refr_timer(disp) : NULL;
    lv_indev_t *indev = display_get_input_dev();
    lv_timer_t *read = indev ? lv_indev_get_read_timer(indev) : NULL;
    if (on) {
        panel_cmd(0x11);                 /* sleep out */
        vTaskDelay(pdMS_TO_TICKS(120));  /* as in the BSP's init sequence */
        taskENTER_CRITICAL(&s_on_mux);
        s_on_since_us = esp_timer_get_time();
        taskEXIT_CRITICAL(&s_on_mux);
        atomic_store(&s_screen_on, true);
        wrist_wake_screen_on();
        watch_face_refresh();            /* the time, before the first frame */
        lv_obj_invalidate(lv_screen_active());
        lv_obj_invalidate(lv_layer_top());
        if (refr) lv_timer_resume(refr);
        if (disp) lv_refr_now(disp);
        panel_cmd(0x29);                 /* display on */
        bsp_display_brightness_set(s_brightness);
        if (read) lv_timer_set_period(read, LV_DEF_REFR_PERIOD);
        ESP_LOGI(TAG, "screen on");
    } else {
        bsp_display_backlight_off();
        panel_cmd(0x28);                 /* display off */
        panel_cmd(0x10);                 /* sleep in */
        if (refr) lv_timer_pause(refr);
        if (read) lv_timer_set_period(read, OFF_TOUCH_MS);
        atomic_store(&s_screen_on, false);
        taskENTER_CRITICAL(&s_on_mux);
        s_on_total_us += esp_timer_get_time() - s_on_since_us;
        taskEXIT_CRITICAL(&s_on_mux);
        ESP_LOGI(TAG, "screen off");
    }
}

static void power_timer_cb(lv_timer_t *t)
{
    LV_UNUSED(t);
    bool on = atomic_load(&s_screen_on);
    if (atomic_exchange(&s_bright_req, false) && on) {
        bsp_display_brightness_set(s_brightness);
    }

    if (atomic_exchange(&s_sleep_req, false)) {
        if (on) {
            set_on(false);
        }
        return;
    }

    if (atomic_exchange(&s_wake_req, false)) {
        if (!on) {
            ESP_LOGI(TAG, "woken by request");
            log_wake(atomic_load(&s_wake_why));
        }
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
            ESP_LOGI(TAG, "woken by glance");
            log_wake(atomic_load(&s_glance_why));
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
    /* Put away (wrist_wake has waited 2 s): off, also in apps and games. */
    if (away && (s_glance || inactive > TOUCH_HOLD_MS)) {
        ESP_LOGI(TAG, "wrist turned away");
        set_on(false);
        return;
    }
    /* A game in play stays lit; apps and menus wait at least 10 s; on the
     * face, the chosen timeout, or 5 s when the watch lies still. */
    if (ui_apps_keep_awake()) {
        return;
    }
    bool menu = ui_apps_is_open() || ui_chooser_is_open() || calendar_is_open() || wifi_setup_ui_is_open() ||
                ui_quick_is_open();
    /* The face changes once a second at most: check for changes 5 times a
     * second instead of 30, back to full speed as soon as it's touched. */
    lv_display_t *disp = lv_display_get_default();
    lv_timer_t *refr = disp ? lv_display_get_refr_timer(disp) : NULL;
    uint32_t period = !menu && inactive > 1000 ? IDLE_REFR_MS : LV_DEF_REFR_PERIOD;
    if (refr && period != s_refr_period) {
        lv_timer_set_period(refr, period);
        s_refr_period = period;
    }
    if (!menu && inactive > STILL_TIMEOUT_MS && lv_tick_elaps(s_wake_tick) > STILL_TIMEOUT_MS &&
        wrist_wake_still_ms() > STILL_TIMEOUT_MS) {
        ESP_LOGI(TAG, "lying still");
        set_on(false);
        return;
    }
    /* Grace period after a wake so a stale inactivity value can't
     * immediately turn the screen off again. */
    uint32_t timeout = s_glance ? GLANCE_TIMEOUT_MS : s_timeout_ms;
    if (menu && !s_glance && timeout < MENU_TIMEOUT_MS) timeout = MENU_TIMEOUT_MS;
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
        lv_display_trigger_activity(NULL);   /* else it goes dark again in a second */
        s_wake_tick = lv_tick_get();
        s_glance = false;
        ESP_LOGI(TAG, "woken by touch");
        log_wake(SCREEN_WHY_TOUCH);
        set_on(true);
        return;
    }
    /* Lit and idle, the face redraws at IDLE_REFR_MS; a touch is the start
     * of a swipe or a tap, so back to full rate now, not at this module's
     * next check up to 100 ms later. */
    lv_display_t *disp = lv_display_get_default();
    lv_timer_t *refr = disp ? lv_display_get_refr_timer(disp) : NULL;
    if (refr && s_refr_period != LV_DEF_REFR_PERIOD) {
        lv_timer_set_period(refr, LV_DEF_REFR_PERIOD);
        lv_timer_ready(refr);
        s_refr_period = LV_DEF_REFR_PERIOD;
    }
}

/* Why this start: out of deep sleep (and what woke it), a crash, or a
 * plain power-on or reset. */
static screen_why_t start_why(void)
{
    switch (esp_sleep_get_wakeup_cause()) {
    case ESP_SLEEP_WAKEUP_EXT1:  return SCREEN_WHY_DS_MOTION;
    case ESP_SLEEP_WAKEUP_EXT0:  return SCREEN_WHY_DS_BOOT;
    case ESP_SLEEP_WAKEUP_TIMER: return SCREEN_WHY_DS_ALARM;
    default: break;
    }
    switch (esp_reset_reason()) {
    case ESP_RST_PANIC:
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:
    case ESP_RST_BROWNOUT:
        return SCREEN_WHY_CRASH;
    default:
        return SCREEN_WHY_START;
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
    screen_why_t why = start_why();
    ESP_LOGI(TAG, "start: wakeup cause %d, reset reason %d", (int)esp_sleep_get_wakeup_cause(),
             (int)esp_reset_reason());
    log_wake(why);
    lv_timer_create(power_timer_cb, 100, NULL);

    lv_indev_t *indev = display_get_input_dev();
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

void screen_power_wake(screen_why_t why)
{
    atomic_store(&s_wake_why, why);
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

void screen_power_set_brightness(int percent)
{
    if (percent < 5) percent = 5;
    if (percent > 100) percent = 100;
    s_brightness = percent;
    atomic_store(&s_bright_req, true);   /* applied in the LVGL task */
}

int screen_power_brightness(void)
{
    return s_brightness;
}

void screen_power_hold(bool hold)
{
    atomic_store(&s_hold, hold);
}

void screen_power_glance(screen_why_t why)
{
    atomic_store(&s_glance_why, why);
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

uint32_t screen_power_on_seconds(void)
{
    taskENTER_CRITICAL(&s_on_mux);
    int64_t t = s_on_total_us;
    if (atomic_load(&s_screen_on)) t += esp_timer_get_time() - s_on_since_us;
    taskEXIT_CRITICAL(&s_on_mux);
    return (uint32_t)(t / 1000000);
}
