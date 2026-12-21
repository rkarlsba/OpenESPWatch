/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Deep sleep when lying still, at night or always (night_sleep.h). */

#include "night_sleep.h"

#include <time.h>

#include "driver/gpio.h"
#include "driver/rtc_io.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lvgl.h"
#include "soc/soc_caps.h"

#include "battstats.h"
#include "board.h"
#include "chrono.h"
#include "power.h"
#include "screen_power.h"
#include "settings.h"
#include "steps.h"
#include "wrist_wake.h"

#if BOARD_DEEP_SLEEP
static const char *TAG = "night";
#endif

#define CHECK_MS        60000
#define STILL_MS        (10 * 60 * 1000U)
#define ALARM_EARLY_S   90

static deep_sleep_mode_t s_mode = DEEP_SLEEP_NIGHT;
static uint8_t s_from = 22, s_to = 7;

bool night_sleep_available(void)
{
    return BOARD_DEEP_SLEEP;
}

deep_sleep_mode_t night_sleep_mode(void)
{
    return night_sleep_available() ? s_mode : DEEP_SLEEP_OFF;
}

void night_sleep_set_mode(deep_sleep_mode_t mode)
{
    if (mode >= DEEP_SLEEP_MODE_COUNT) return;
    s_mode = mode;
    uint8_t v = mode;
    settings_set_blob("nightsleep", &v, 1);   /* 0/1 as the old on/off */
}

void night_sleep_window(int *from, int *to)
{
    *from = s_from;
    *to = s_to;
}

void night_sleep_set_window(int from, int to)
{
    if (from < 0 || from > 23 || to < 0 || to > 23) return;
    s_from = from;
    s_to = to;
    uint8_t v[2] = { s_from, s_to };
    settings_set_blob("nightwin", v, 2);
}

#if BOARD_DEEP_SLEEP
static const gpio_num_t s_hold[] = BOARD_DEEP_HOLD_PINS;
#endif

void night_sleep_boot(void)
{
#if BOARD_DEEP_SLEEP
    esp_sleep_wakeup_cause_t why = esp_sleep_get_wakeup_cause();
    if (why == ESP_SLEEP_WAKEUP_UNDEFINED) return;
    gpio_deep_sleep_hold_dis();
    for (size_t i = 0; i < sizeof(s_hold) / sizeof(s_hold[0]); i++) gpio_hold_dis(s_hold[i]);
    rtc_gpio_deinit(BOARD_BOOT_GPIO);
    rtc_gpio_deinit(BOARD_IMU_INT_GPIO);
    ESP_LOGI(TAG, "woken from deep sleep by %s",
             why == ESP_SLEEP_WAKEUP_EXT0 ? "BOOT" : why == ESP_SLEEP_WAKEUP_EXT1 ? "motion" :
             why == ESP_SLEEP_WAKEUP_TIMER ? "an alarm" : "something");
#endif
}

#if BOARD_DEEP_SLEEP
static bool night_now(time_t now)
{
    struct tm tm;
    localtime_r(&now, &tm);
    if (tm.tm_year + 1900 < 2024) return false;      /* no time */
    if (s_from == s_to) return true;
    if (s_from > s_to) return tm.tm_hour >= s_from || tm.tm_hour < s_to;
    return tm.tm_hour >= s_from && tm.tm_hour < s_to;
}

static void sleep_now(time_t now)
{
    /* Re-arming may disturb the line for a moment: give the wrist task a
     * chance to react, and only sleep if the IMU is still waiting in WoM
     * (otherwise nothing would wake the watch on motion). */
    bool armed = wrist_wake_deep_sleep_wom();
    vTaskDelay(pdMS_TO_TICKS(50));
    if (!armed || !wrist_wake_in_wom()) {
        ESP_LOGW(TAG, "IMU not ready for deep sleep; staying up");
        return;
    }
    time_t alarm = chrono_next_alarm(now);
    ESP_LOGI(TAG, "deep sleep until moved%s", alarm ? " or the next alarm" : "");
    steps_save();
    battstats_save();

    /* Motor and amplifier off, display and touch out of reset. */
    gpio_set_level((gpio_num_t)BOARD_MOTOR_GPIO, 0);
    for (size_t i = 0; i < sizeof(s_hold) / sizeof(s_hold[0]); i++) gpio_hold_en(s_hold[i]);
    gpio_deep_sleep_hold_en();

    esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_ON);
    rtc_gpio_pullup_en(BOARD_BOOT_GPIO);
    rtc_gpio_pulldown_dis(BOARD_BOOT_GPIO);
    esp_sleep_enable_ext0_wakeup(BOARD_BOOT_GPIO, 0);
    rtc_gpio_pullup_dis(BOARD_IMU_INT_GPIO);
    rtc_gpio_pulldown_en(BOARD_IMU_INT_GPIO);
    esp_sleep_enable_ext1_wakeup_io(1ULL << BOARD_IMU_INT_GPIO, ESP_EXT1_WAKEUP_ANY_HIGH);
    if (alarm) {
        int64_t s = (int64_t)(alarm - now) - ALARM_EARLY_S;
        esp_sleep_enable_timer_wakeup((uint64_t)(s > 1 ? s : 1) * 1000000ULL);
    }
    esp_deep_sleep_start();
}

static void check_cb(lv_timer_t *t)
{
    (void)t;
    if (s_mode == DEEP_SLEEP_OFF || screen_power_is_on() || chrono_busy()) return;
    if (wrist_wake_still_ms() < STILL_MS || !wrist_wake_in_wom()) return;
    time_t now = time(NULL);
    if (s_mode == DEEP_SLEEP_NIGHT && !night_now(now)) return;
    time_t alarm = chrono_next_alarm(now);
    if (alarm && alarm - now < 2 * ALARM_EARLY_S) return;     /* nearly time */
    power_status_t p;
    power_read(&p);
    if (!p.ok || p.vbus_present) return;
    sleep_now(now);
}
#endif

void night_sleep_start(void)
{
#if BOARD_DEEP_SLEEP
    uint8_t v = 1;
    size_t len = 1;
    if (settings_get_blob("nightsleep", &v, &len) && len == 1 && v < DEEP_SLEEP_MODE_COUNT) {
        s_mode = (deep_sleep_mode_t)v;
    }
    uint8_t w[2];
    len = 2;
    if (settings_get_blob("nightwin", w, &len) && len == 2 && w[0] < 24 && w[1] < 24) {
        s_from = w[0];
        s_to = w[1];
    }
    lv_timer_create(check_cb, CHECK_MS, NULL);
#endif
}
