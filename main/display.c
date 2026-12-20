/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * Display start-up from the BSP's building blocks. The Waveshare
 * ESP32-S3-Touch-AMOLED-2.06 BSP (2.0.1) adds the CO5300 with
 * lvgl_port_add_disp_rgb(), which registers RGB-panel callbacks on what is
 * a QSPI panel (writing past the panel object) and makes LVGL wait for a
 * vsync that never comes. This does what its bsp_display_start() does,
 * with lvgl_port_add_disp(), as the C6 BSP did, and without the BSP's
 * software rotation buffer.
 */

#include "display.h"

#include "esp_log.h"
#include "esp_lvgl_port.h"
#include "bsp/esp-bsp.h"
#include "bsp/display.h"
#include "bsp/touch.h"

static const char *TAG = "display";

static lv_indev_t *s_indev;

/* The CO5300 wants areas that start on even and end on odd coordinates. */
static void rounder_cb(lv_event_t *e)
{
    lv_area_t *area = lv_event_get_param(e);
    area->x1 &= ~1;
    area->y1 &= ~1;
    area->x2 |= 1;
    area->y2 |= 1;
}

lv_display_t *display_start(void)
{
    const lvgl_port_cfg_t port_cfg = ESP_LVGL_PORT_INIT_CONFIG();
    if (lvgl_port_init(&port_cfg) != ESP_OK) {
        ESP_LOGE(TAG, "lvgl_port_init failed");
        return NULL;
    }

    const bsp_display_config_t panel_cfg = {
        .max_transfer_sz = BSP_LCD_H_RES * BSP_LCD_V_RES * BSP_LCD_BITS_PER_PIXEL / 8,
    };
    esp_lcd_panel_handle_t panel = NULL;
    esp_lcd_panel_io_handle_t io = NULL;
    if (bsp_display_new(&panel_cfg, &panel, &io) != ESP_OK) {
        ESP_LOGE(TAG, "panel init failed");
        return NULL;
    }

    const lvgl_port_display_cfg_t disp_cfg = {
        .io_handle = io,
        .panel_handle = panel,
#if CONFIG_SPIRAM
        /* With PSRAM taking Wi-Fi, BLE and large allocations, internal RAM
         * has room for two 40-line buffers (33 KB each; 64 lines left the
         * BLE controller short of memory). They stay
         * internal: the SPI panel IO can't DMA from PSRAM and would copy
         * every transfer through an internal bounce buffer. */
        .buffer_size = BSP_LCD_H_RES * 40,
        .double_buffer = true,
#else
        /* The same RAM as one buffer of BUF_HEIGHT lines, split in two:
         * LVGL draws into one half while the other goes to the panel,
         * instead of waiting for every transfer. */
        .buffer_size = BSP_LCD_H_RES * (CONFIG_BSP_DISPLAY_LVGL_BUF_HEIGHT / 2),
        .double_buffer = true,
#endif
        .hres = BSP_LCD_H_RES,
        .vres = BSP_LCD_V_RES,
        .color_format = LV_COLOR_FORMAT_RGB565,
        /* No sw_rotate: the display is never rotated, and it would cost a
         * second draw buffer (~33 KB) for rotating into. */
        .flags = {
            .swap_bytes = true,
            .buff_dma = true,
        },
    };
    /* The port sets the (unrotated) orientation through the panel, whose
     * driver logs an error for swap_xy, which the CO5300 can't do. */
    esp_log_level_t lvl = esp_log_level_get("sh8601");
    esp_log_level_set("sh8601", ESP_LOG_NONE);
    lv_display_t *disp = lvgl_port_add_disp(&disp_cfg);
    esp_log_level_set("sh8601", lvl);
    if (!disp) {
        ESP_LOGE(TAG, "lvgl_port_add_disp failed");
        return NULL;
    }
    lv_display_add_event_cb(disp, rounder_cb, LV_EVENT_INVALIDATE_AREA, NULL);

    esp_lcd_touch_handle_t tp = NULL;
    if (bsp_touch_new(NULL, &tp) == ESP_OK && tp) {
        const lvgl_port_touch_cfg_t touch_cfg = { .disp = disp, .handle = tp };
        s_indev = lvgl_port_add_touch(&touch_cfg);
    }
    if (!s_indev) {
        ESP_LOGE(TAG, "touch init failed");
        return NULL;
    }

    bsp_display_brightness_init();
    return disp;
}

lv_indev_t *display_get_input_dev(void)
{
    return s_indev;
}
