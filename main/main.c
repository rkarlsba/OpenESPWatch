#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "esp_log.h"
#include "esp_heap_caps.h"

#include "lvgl.h"
#include "esp_lvgl_port.h"
#include "esp_pm.h"
#include "esp_timer.h"
#include "driver/gpio.h"
#include "bsp/esp-bsp.h"
#include "board.h"
#include "display.h"
#include "bsp/display.h"

#include "watch_face.h"
#include "screen_power.h"
#include "chrono.h"
#include "logsink.h"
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
#include "status_bar.h"
#include "ble_wifi.h"
#include "notify.h"
#include "flight_mode.h"
#include "battstats.h"
#include "steps.h"
#include "night_sleep.h"

static const char *TAG = "app_main";

/* LVGL's tick from esp_timer instead of the port's 5 ms periodic timer,
 * which would wake the CPU 200 times a second. */
static uint32_t lv_tick_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

/* Automatic light sleep between events: the CPU clocks down to 40 MHz and
 * sleeps whenever nothing is due (BLE keeps its connection; Wi-Fi uses
 * modem sleep). Drivers hold locks while they need the clock. */
static void power_save_init(void)
{
    if (bsp_display_lock(0)) {
        lvgl_port_stop();            /* stops the tick timer, and LVGL's timers... */
        lv_tick_set_cb(lv_tick_ms);
        lv_timer_enable(true);       /* ...which we want back */
        bsp_display_unlock();
    }
    /* Light sleep must leave every pin the board uses as it is (board.h):
     * isolated, the display and touch reset lines, QSPI chip select and
     * I2C float, the panel and touch controller glitch or reset, and
     * phantom touches wake the screen over and over. */
    static const gpio_num_t pins[] = BOARD_SLEEP_HOLD_PINS;
    for (size_t i = 0; i < sizeof(pins) / sizeof(pins[0]); i++) {
        gpio_sleep_sel_dis(pins[i]);
    }
#if CONFIG_PM_ENABLE
    esp_pm_config_t pm = { .max_freq_mhz = BOARD_CPU_MAX_MHZ, .min_freq_mhz = 40, .light_sleep_enable = true };
    esp_err_t err = esp_pm_configure(&pm);
    ESP_LOGI(TAG, "power management: %s", esp_err_to_name(err));
#endif
}

void app_main(void)
{
    ESP_LOGI(TAG, WATCH_NAME " " WATCH_VERSION_FULL);
    night_sleep_boot();
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);
    assets_init();
    settings_init();
    flight_mode_init();
    steps_init();
    logsink_init();
    weather_init();
    units_init();

    lv_display_t *disp = display_start();
    if (disp == NULL) {
        ESP_LOGE(TAG, "display_start failed");
        return;
    }
    power_save_init();
    /* After the BSP has brought up the shared I2C bus. */
    power_init();
    power_usb_watch_start();
    clock_init();
    battstats_start();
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
        status_bar_create();
        ui_nav_create();
        screen_power_init();
        notify_ui_init();
        chrono_init();
        night_sleep_start();
        bsp_display_unlock();
    } else {
        ESP_LOGE(TAG, "could not take display lock");
        return;
    }

    wifi_mgr_init();
    wrist_wake_start();
    buttons_start();
    ble_wifi_init();
    if (!flight_mode_on()) {
        ble_time_start();
    }
    wifi_mgr_auto_sync_start();
    ESP_LOGI(TAG, "free heap %u, largest block %u",
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
#if CONFIG_SPIRAM
    ESP_LOGI(TAG, "PSRAM free %u", (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
#endif

    while (1) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
