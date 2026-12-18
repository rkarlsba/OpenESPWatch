/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Flight mode (flight_mode.h). */

#include "flight_mode.h"

#include <stdint.h>

#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "ble_time.h"
#include "settings.h"
#include "wifi_mgr.h"

static const char *TAG = "flight";

#define KEY "flight"

static bool s_on;

void flight_mode_init(void)
{
    uint8_t v = 0;
    size_t len = 1;
    if (settings_get_blob(KEY, &v, &len) && len == 1) {
        s_on = v != 0;
    }
    if (s_on) {
        ESP_LOGI(TAG, "flight mode: no Bluetooth, no Wi-Fi");
    }
}

bool flight_mode_on(void)
{
    return s_on;
}

void flight_mode_set(bool on)
{
    if (on == s_on) return;
    uint8_t v = on;
    settings_set_blob(KEY, &v, 1);
    if (on) {
        /* The Bluetooth stack can't be taken down cleanly at run time;
         * a restart brings the watch up without it. */
        ESP_LOGI(TAG, "flight mode on: restarting without radios");
        vTaskDelay(pdMS_TO_TICKS(200));
        esp_restart();
    }
    s_on = false;
    ESP_LOGI(TAG, "flight mode off");
    ble_time_start();
    /* The saved Wi-Fi mode again: off stays off. */
    wifi_mgr_set_mode(wifi_mgr_mode());
}
