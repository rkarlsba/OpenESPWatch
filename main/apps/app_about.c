/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * About the watch: name, firmware, chip, Bluetooth address, uptime and
 * battery, last in the app list so it is found without Debug.
 */

#include <stdio.h>
#include <string.h>

#include "esp_chip_info.h"
#include "esp_mac.h"
#include "sdkconfig.h"

#include "diag.h"
#include "ui_apps.h"
#include "ui_icons.h"
#include "watch_fonts.h"

static void row(lv_obj_t *root, const char *key, const char *val)
{
    lv_obj_t *k = lv_label_create(root);
    lv_obj_set_style_text_font(k, &watch_font_20, 0);
    lv_obj_set_style_text_color(k, lv_color_hex(0x9090A0), 0);
    lv_label_set_text(k, key);

    lv_obj_t *v = lv_label_create(root);
    lv_obj_set_style_text_font(v, &watch_font_24, 0);
    lv_obj_set_width(v, LV_PCT(100));
    lv_label_set_long_mode(v, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_style_pad_bottom(v, 4, 0);
    lv_label_set_text(v, val);
}

static void about_open(lv_obj_t *root)
{
    static diag_t d;
    diag_collect(&d);
    esp_chip_info_t chip;
    esp_chip_info(&chip);
    uint8_t mac[6] = {0};
    esp_read_mac(mac, ESP_MAC_BT);

    /* Vertical scrolling only, so horizontal swipes still navigate. */
    lv_obj_add_flag(root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(root, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(root, LV_SCROLLBAR_MODE_ACTIVE);
    lv_obj_set_style_pad_hor(root, UI_PAD_HOR, 0);
    lv_obj_set_style_pad_top(root, UI_APP_TOP, 0);
    lv_obj_set_style_pad_bottom(root, UI_PAD_BOTTOM, 0);
    lv_obj_set_style_pad_row(root, 6, 0);
    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);

    lv_obj_t *title = lv_label_create(root);
    lv_obj_set_style_text_font(title, &watch_font_32, 0);
    lv_obj_set_style_pad_bottom(title, 8, 0);
    lv_label_set_text(title, tr(S_ABOUT));

#if CONFIG_IDF_TARGET_ESP32S3
    const char *chip_name = "ESP32-S3";
#elif CONFIG_IDF_TARGET_ESP32C6
    const char *chip_name = "ESP32-C6";
#else
    const char *chip_name = CONFIG_IDF_TARGET;
#endif
    char buf[64];
    row(root, tr(S_ABOUT_NAME), d.ble.name);
    row(root, tr(S_DBG_FIRMWARE), d.fw_version);
    row(root, tr(S_ABOUT_BUILT), d.fw_built);
    row(root, "Git", d.fw_git);
    row(root, "ESP-IDF", d.idf_version);
    snprintf(buf, sizeof(buf), "%s rev %d.%d · %d MHz", chip_name, chip.revision / 100,
             chip.revision % 100, CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ);
    row(root, tr(S_ABOUT_CHIP), buf);
    snprintf(buf, sizeof(buf), "%02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2], mac[3],
             mac[4], mac[5]);
    row(root, "Bluetooth", buf);
    snprintf(buf, sizeof(buf), "%lldd %02lld:%02lld", d.uptime_s / 86400, d.uptime_s / 3600 % 24,
             d.uptime_s / 60 % 60);
    row(root, tr(S_DBG_UPTIME), buf);
    if (d.power.ok && d.power.battery_present) {
        snprintf(buf, sizeof(buf), "%d %%", d.power.battery_percent);
    } else {
        strlcpy(buf, "–", sizeof(buf));
    }
    row(root, tr(S_DBG_BATTERY), buf);
}

static void about_close(void)
{
}

const watch_app_t app_about = {
    .name = S_ABOUT,
    .icon = ui_icon_app_about,
    .open = about_open,
    .close = about_close,
};
