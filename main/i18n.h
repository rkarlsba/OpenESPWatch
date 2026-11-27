/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    S_BLE_CONNECTED,
    S_BLE_WAITING,
    S_WIFI_OFF,
    S_WIFI_CONNECTING,
    S_WIFI_CONNECTED,
    S_WIFI_SYNCED,
    S_WIFI_NO_CONFIG,
    S_WIFI_FAILED,
    S_FACE_FMT,
    S_LANGUAGE,
    S_SCANNING,
    S_SCAN_START_FAILED,
    S_PICK_NETWORK,
    S_NO_NETWORKS,
    S_SCAN_FAILED,
    S_SEARCH_AGAIN,
    S_CANCEL,
    S_PASSWORD_FOR,
    S_PASSWORD,
    S_OPEN,
    S_PAIR_QUESTION,
    S_PAIR_CODE,
    S_YES,
    S_NO,
    S_UNKNOWN_DEVICE,
    S_FACE_CLASSIC,
    S_FACE_GUILLOCHE,
    S_APPS,
    S_APP_DEBUG,
    S_DBG_TIME,
    S_DBG_UPTIME,
    S_DBG_BATTERY,
    S_DBG_CHARGING,
    S_DBG_DISCHARGING,
    S_DBG_IDLE,
    S_DBG_NO_BATTERY,
    S_DBG_ACCEL,
    S_DBG_WRIST,
    S_DBG_MEMORY,
    S_DBG_TOUCH,
    S_DBG_FIRMWARE,
    S_DBG_TEMP,
    S_DBG_NONE,
    S_DBG_SCREEN_ON,
    S_HOLD_FOR_NETWORKS,
    S_DBG_SEC_TIME,
    S_DBG_SEC_POWER,
    S_DBG_SEC_MOTION,
    S_DBG_SEC_RADIO,
    S_DBG_SEC_SYSTEM,
    S_DBG_ARMED,
    S_DBG_FACING,
    S_DBG_SAMPLES,
    S_DBG_LAST_CONTACT,
    S_DBG_NEVER,
    S_DBG_PAIRED,
    S_DBG_PSRAM,
    S_DBG_KEEP_ON,
    S_DBG_HOLD_SETTINGS,
    S_SETTINGS,
    S_APP_SNAKE,
    S_SNAKE_START,
    S_SNAKE_PAUSED,
    S_SNAKE_OVER,
    S_SNAKE_SCORE,
    S_APP_WEATHER,
    S_WX_NO_DATA,
    S_WX_UPDATED,
    S_WX_SOURCE,
    S_WX_TODAY,
    S_WEEKDAYS,
    S_SCREEN_OFF_FMT,
    S_SCR_ALWAYS,
    S_SCR_BATTERY,
    S_SCR_NEVER,
    S_MONTHS,
    S_WATCH_FACE,
    S_SCREEN_OFF,
    S_UNITS,
    S_UNITS_FMT,
    S_UNITS_AUTO,
    S_UNITS_METRIC,
    S_UNITS_UK,
    S_UNITS_US,
    S_WIFI_MODE,
    S_WIFI_MODE_FMT,
    S_WIFI_MODE_OFF,
    S_WIFI_MODE_ON,
    S_WIFI_MODE_PERIODIC,
    S_COUNT
} i18n_str_t;

/* Number of supported languages; index 0 is English (UK), the default. */
int i18n_lang_count(void);
const char *i18n_lang_code(int idx);
const char *i18n_lang_native_name(int idx);
/* Index for a language code, or -1. */
int i18n_lang_find(const char *code);

/* Set the active language (from settings). Unknown codes fall back to English. */
void i18n_set_lang(const char *code);

/* Translated UTF-8 string in the active language. */
const char *tr(i18n_str_t s);

#ifdef __cplusplus
}
#endif
