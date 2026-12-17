/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * Side buttons. BOOT (board.h; a strapping pin, free after boot, active low);
 * PWR goes to the AXP2101, which latches short presses in an IRQ status
 * register. Both are polled from a small task; the UI picks presses up in
 * the LVGL task (ui_nav.c): BOOT = back to the watch face, PWR = screen
 * on/off. Both held for 3 s restart the watch. A long PWR press alone is
 * still the AXP2101's hardware power-off.
 */

#include "buttons.h"

#include <stdatomic.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_system.h"

#include "board.h"
#include "power.h"
#include "screen_power.h"

static const char *TAG = "buttons";

#define BOOT_GPIO BOARD_BOOT_GPIO
#define POLL_MS   40
#define DARK_POLL_MS 80   /* screen off: fewer wakeups */
#define RESET_MS  3000   /* BOOT and PWR held together: restart */

static atomic_bool s_boot = false;
static atomic_bool s_power = false;

static void task(void *arg)
{
    (void)arg;
    int stable = 1, count = 0, div = 0, both_ms = 0;
    bool pwr_held = false;
    while (1) {
        bool dark = !screen_power_is_on();
        vTaskDelay(pdMS_TO_TICKS(dark ? DARK_POLL_MS : POLL_MS));
        /* Debounce: the level must hold for two polls before it counts. */
        int level = gpio_get_level(BOOT_GPIO);
        if (level != stable) {
            /* Two polls to debounce; one while dark, where any press only wakes. */
            if (++count >= (dark ? 1 : 2)) {
                stable = level;
                count = 0;
                if (level == 0) {
                    atomic_store(&s_boot, true);
                }
            }
        } else {
            count = 0;
        }
        if (++div >= 3) {   /* PWR via I2C every ~120 ms (240 ms dark) */
            div = 0;
            if (power_key_poll(&pwr_held)) {
                atomic_store(&s_power, true);
            }
        }
        /* The way out of anything: hold both buttons. */
        if (stable == 0 && pwr_held) {
            both_ms += dark ? DARK_POLL_MS : POLL_MS;
            if (both_ms >= RESET_MS) {
                ESP_LOGW(TAG, "BOOT + PWR held: restarting");
                vTaskDelay(pdMS_TO_TICKS(100));
                esp_restart();
            }
        } else {
            both_ms = 0;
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
