#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "esp_log.h"
#include "esp_heap_caps.h"

#include "lvgl.h"
#include "bsp/esp-bsp.h"
#include "bsp/display.h"

#include "watch_face.h"
#include "screen_power.h"
#include "chrono.h"
#include "ble_time.h"
#include "ui_nav.h"
#include "clock.h"
#include "wrist_wake.h"
#include "wifi_mgr.h"
#include "settings.h"
#include "assets.h"
#include "buttons.h"
#include "build_info.h"
#include "weather.h"
#include "units.h"
#include "power.h"
#include "ui_apps.h"
#include "ble_wifi.h"
#include "notify.h"

static const char *TAG = "app_main";

void app_main(void)
{
    ESP_LOGI(TAG, WATCH_NAME " " WATCH_VERSION_FULL);
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);
    assets_init();
    settings_init();
    weather_init();
    units_init();

    lv_display_t *disp = bsp_display_start();
    if (disp == NULL) {
        ESP_LOGE(TAG, "bsp_display_start failed");
        return;
    }
    /* After the BSP has brought up the shared I2C bus. */
    power_init();
    clock_init();
    power_status_t pw;
    power_read(&pw);
    ESP_LOGI(TAG, "power: battery %s %d%% %d mV, charge %d, USB %s %d mV, %.1f C",
             pw.battery_present ? "yes" : "no", pw.battery_percent, pw.battery_mv, pw.charge,
             pw.vbus_present ? "yes" : "no", pw.vbus_mv, pw.die_temp_c);
    bsp_display_backlight_on();

    if (bsp_display_lock(0)) {
        lv_obj_t *scr = lv_screen_active();
        lv_obj_clean(scr);
        lv_obj_set_style_bg_color(scr, lv_color_black(), 0);
        watch_face_create();
        ui_apps_create();
        ui_nav_create();
        screen_power_init();
        notify_ui_init();
        chrono_init();
        bsp_display_unlock();
    } else {
        ESP_LOGE(TAG, "could not take display lock");
        return;
    }

    wifi_mgr_init();
    wrist_wake_start();
    buttons_start();
    ble_wifi_init();
    ble_time_start();
    wifi_mgr_auto_sync_start();
    ESP_LOGI(TAG, "free heap %u, largest block %u",
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));

    while (1) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
