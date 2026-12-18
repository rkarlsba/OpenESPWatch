/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * Vibration motor (vibrate.h). The motor's supply (ALDO3 on the PMU) is
 * only switched on while it runs. Patterns run from an esp_timer.
 */

#include "vibrate.h"

#include <stdint.h>

#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_timer.h"

#include "board.h"
#include "power.h"
#include "settings.h"

static const char *TAG = "vibrate";

static esp_timer_handle_t s_timer;
static bool s_enabled = true;
static bool s_init;
static const uint16_t *s_pattern;     /* on, off, on, off … ms; 0 ends */
static int s_step;
static bool s_repeat;

/* Alarm: two buzzes, a pause, again. Message: one short buzz. */
static const uint16_t RING[] = { 400, 200, 400, 1200, 0 };
static const uint16_t SHORT[] = { 180, 0 };

bool vibrate_available(void)
{
    return BOARD_MOTOR_GPIO >= 0;
}

static void motor(bool on)
{
#if BOARD_MOTOR_GPIO >= 0
    gpio_set_level((gpio_num_t)BOARD_MOTOR_GPIO, on);
#else
    (void)on;
#endif
}

static void stop_locked(void)
{
    esp_timer_stop(s_timer);
    motor(false);
    power_aldo3(false);
    s_pattern = NULL;
}

static void step_cb(void *arg)
{
    (void)arg;
    if (!s_pattern) return;
    if (!s_pattern[s_step]) {
        if (!s_repeat) {
            stop_locked();
            return;
        }
        s_step = 0;
    }
    motor(!(s_step & 1));
    esp_timer_start_once(s_timer, (uint64_t)s_pattern[s_step] * 1000);
    s_step++;
}

static void init(void)
{
    if (s_init) return;
    s_init = true;
    uint8_t v = 1;
    size_t len = 1;
    if (settings_get_blob("vibrate", &v, &len) && len == 1) s_enabled = v != 0;
#if BOARD_MOTOR_GPIO >= 0
    const gpio_config_t cfg = { .pin_bit_mask = 1ULL << BOARD_MOTOR_GPIO, .mode = GPIO_MODE_OUTPUT };
    gpio_config(&cfg);
#endif
    motor(false);
    const esp_timer_create_args_t args = { .callback = step_cb, .name = "vibrate" };
    esp_timer_create(&args, &s_timer);
}

static void run(const uint16_t *pattern, bool repeat)
{
    if (!vibrate_available()) return;
    init();
    if (!s_enabled) return;
    stop_locked();
    power_aldo3(true);
    s_pattern = pattern;
    s_repeat = repeat;
    s_step = 0;
    step_cb(NULL);
}

bool vibrate_enabled(void)
{
    if (!vibrate_available()) return false;
    init();
    return s_enabled;
}

void vibrate_set_enabled(bool on)
{
    if (!vibrate_available()) return;
    init();
    s_enabled = on;
    uint8_t v = on;
    settings_set_blob("vibrate", &v, 1);
    if (on) vibrate_short(); else vibrate_stop();
    ESP_LOGI(TAG, "vibration %s", on ? "on" : "off");
}

void vibrate_short(void) { run(SHORT, false); }
void vibrate_ring_start(void) { run(RING, true); }

void vibrate_stop(void)
{
    if (!vibrate_available() || !s_init) return;
    stop_locked();
}
