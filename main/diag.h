/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

#include "ble_time.h"
#include "power.h"
#include "wifi_mgr.h"
#include "wrist_wake.h"

#ifdef __cplusplus
extern "C" {
#endif

/* One snapshot of everything the debug views show. */
typedef struct {
    time_t now;
    bool rtc_ok;
    struct tm rtc;            /* UTC */
    int64_t uptime_s;
    power_status_t power;
    bool imu_ok;
    wrist_sample_t imu;
    uint32_t heap_free, heap_min, heap_largest, heap_total;
    wifi_mgr_state_t wifi_state;
    bool wifi_ntp;
    char wifi_ssid[33];
    char wifi_ip[16];
    int wifi_rssi, wifi_channel;  /* 0 when not connected */
    ble_stats_t ble;
    char fw_version[16], fw_built[24], fw_git[24], idf_version[32];
} diag_t;

void diag_collect(diag_t *d);

/* Machine-readable "key=value" lines (UTF-8, untranslated) for the phone
 * app. Returns the length written. */
size_t diag_format(const diag_t *d, char *buf, size_t len);

/* Power management since boot (needs CONFIG_PM_PROFILING), one short
 * untranslated line per item: the share of time in each mode (light
 * sleep and the CPU frequencies), light sleeps per minute and how many
 * were refused, and the locks held for at least 1 % of the time. Empty
 * without profiling. */
size_t diag_pm_summary(char *buf, size_t len);

#ifdef __cplusplus
}
#endif
