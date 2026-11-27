/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * Side buttons. BOOT is GPIO9 (strapping pin, free after boot, active low);
 * PWR goes to the AXP2101, which latches short presses in an IRQ status
 * register. Both are polled from a small task; the UI picks presses up in
 * the LVGL task (ui_nav.c): BOOT = back to the watch face, PWR = screen
 * on/off. A long PWR press is still the AXP2101's hardware power-off.
 */

#include "buttons.h"

#include <stdatomic.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "esp_log.h"

#include "power.h"

static const char *TAG = "buttons";

#define BOOT_GPIO GPIO_NUM_9
#define POLL_MS   40

static atomic_bool s_boot = false;
static atomic_bool s_power = false;

static void task(void *arg)
{
    (void)arg;
    int stable = 1, count = 0, div = 0;
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(POLL_MS));
        /* Debounce: the level must hold for two polls before it counts. */
        int level = gpio_get_level(BOOT_GPIO);
        if (level != stable) {
            if (++count >= 2) {
                stable = level;
                count = 0;
                if (level == 0) {
                    atomic_store(&s_boot, true);
                }
            }
        } else {
            count = 0;
        }
        if (++div >= 3) {   /* PWR via I2C every ~120 ms */
            div = 0;
            if (power_key_pressed()) {
                atomic_store(&s_power, true);
            }
        }
    }
}

void buttons_start(void)
{
    const gpio_config_t cfg = {
        .pin_bit_mask = 1ULL << BOOT_GPIO,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    gpio_config(&cfg);
    xTaskCreate(task, "buttons", 2560, NULL, 3, NULL);
    ESP_LOGI(TAG, "BOOT = home, PWR = screen on/off");
}

bool buttons_take_boot(void)
{
    return atomic_exchange(&s_boot, false);
}

bool buttons_take_power(void)
{
    return atomic_exchange(&s_power, false);
}
