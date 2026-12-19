/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Collects diagnostics for the on-watch debug app and the BLE diag read. */

#include "diag.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "esp_wifi.h"

#include "build_info.h"
#include "steps.h"
#include "clock.h"

void diag_collect(diag_t *d)
{
    memset(d, 0, sizeof(*d));
    d->now = time(NULL);
    d->rtc_ok = clock_rtc_read(&d->rtc);
    d->uptime_s = esp_timer_get_time() / 1000000;
    power_read(&d->power);
    d->imu_ok = wrist_wake_get(&d->imu);

    d->heap_free = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    d->heap_min = heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL);
    d->heap_largest = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
    d->heap_total = heap_caps_get_total_size(MALLOC_CAP_INTERNAL);

    d->wifi_state = wifi_mgr_state();
    d->wifi_ntp = wifi_mgr_ntp_synced();
    wifi_mgr_status(d->wifi_ssid, sizeof(d->wifi_ssid), d->wifi_ip, sizeof(d->wifi_ip));
    wifi_ap_record_t ap;
    if (d->wifi_state == WIFI_MGR_CONNECTED && esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
        d->wifi_rssi = ap.rssi;
        d->wifi_channel = ap.primary;
    }

    ble_time_stats(&d->ble);

    const esp_app_desc_t *app = esp_app_get_description();
    strlcpy(d->fw_version, WATCH_VERSION "-" WATCH_CHIP, sizeof(d->fw_version));
    strlcpy(d->fw_built, WATCH_BUILD_TIME, sizeof(d->fw_built));
    strlcpy(d->fw_git, WATCH_GIT, sizeof(d->fw_git));
    strlcpy(d->idf_version, app->idf_ver, sizeof(d->idf_version));
}

typedef struct {
    char *buf;
    size_t len, n;
} out_t;

static void kv(out_t *o, const char *key, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static void kv(out_t *o, const char *key, const char *fmt, ...)
{
    if (o->n >= o->len) {
        return;
    }
    int w = snprintf(o->buf + o->n, o->len - o->n, "%s=", key);
    if (w > 0) o->n += w;
    if (o->n >= o->len) return;
    va_list ap;
    va_start(ap, fmt);
    w = vsnprintf(o->buf + o->n, o->len - o->n, fmt, ap);
    va_end(ap);
    if (w > 0) o->n += w;
    if (o->n < o->len - 1) {
        o->buf[o->n++] = '\n';
        o->buf[o->n] = '\0';
    }
}

size_t diag_format(const diag_t *d, char *buf, size_t len)
{
    out_t o = { buf, len, 0 };
    if (len) buf[0] = '\0';
    kv(&o, "time", "%lld", (long long)d->now);
    if (d->rtc_ok) {
        kv(&o, "rtc", "%02d:%02d:%02d", d->rtc.tm_hour, d->rtc.tm_min, d->rtc.tm_sec);
    }
    kv(&o, "uptime", "%lld", (long long)d->uptime_s);
    if (d->power.ok) {
        kv(&o, "bat", "%d", d->power.battery_present);
        if (d->power.battery_present) {
            kv(&o, "bat_pct", "%d", d->power.battery_percent);
            kv(&o, "bat_mv", "%d", d->power.battery_mv);
            kv(&o, "charge", "%s", d->power.charge == POWER_CHG_CHARGING ? "charging" :
               d->power.charge == POWER_CHG_DISCHARGING ? "discharging" : "idle");
        }
        kv(&o, "usb", "%d", d->power.vbus_present);
        kv(&o, "usb_mv", "%d", d->power.vbus_mv);
        kv(&o, "temp", "%.1f", d->power.die_temp_c);
    }
    if (d->imu_ok) {
        kv(&o, "accel", "%.2f,%.2f,%.2f", d->imu.x, d->imu.y, d->imu.z);
        kv(&o, "raises", "%lu", (unsigned long)d->imu.raises);
        kv(&o, "wom", "%lu x, %u %%", (unsigned long)d->imu.wom_count, (unsigned)d->imu.wom_pct);
        kv(&o, "steps", "%lu", (unsigned long)steps_today());
        kv(&o, "facing", "%d", d->imu.facing);
        kv(&o, "armed", "%d", d->imu.armed);
    }
    kv(&o, "heap", "%lu,%lu,%lu,%lu", (unsigned long)d->heap_free, (unsigned long)d->heap_min,
       (unsigned long)d->heap_largest, (unsigned long)d->heap_total);
    kv(&o, "wifi", "%d", (int)d->wifi_state);
    if (d->wifi_ssid[0]) kv(&o, "ssid", "%s", d->wifi_ssid);
    if (d->wifi_ip[0]) kv(&o, "ip", "%s", d->wifi_ip);
    if (d->wifi_rssi) kv(&o, "rssi", "%d,%d", d->wifi_rssi, d->wifi_channel);
    kv(&o, "ntp", "%d", d->wifi_ntp);
    kv(&o, "ble", "%d,%lu,%ld,%d", d->ble.connected, (unsigned long)d->ble.connections,
       (long)d->ble.last_contact_s, d->ble.bonds);
    kv(&o, "fw", "%s", d->fw_version);
    kv(&o, "built", "%s", d->fw_built);
    kv(&o, "git", "%s", d->fw_git);
    kv(&o, "idf", "%s", d->idf_version);
    return o.n;
}
