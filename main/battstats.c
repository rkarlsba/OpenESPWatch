/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * Battery statistics (battstats.h). Samples are taken from an esp_timer
 * callback; the ring is guarded by a mutex because the Debug app reads it
 * from the LVGL task.
 */

#include "battstats.h"

#include <string.h>
#include <time.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#include "ble_time.h"
#include "diag.h"
#include "flight_mode.h"
#include "power.h"
#include "screen_power.h"
#include "settings.h"
#include "wifi_mgr.h"

static const char *TAG = "battstats";

#define SAMPLE_S     300                     /* every 5 minutes */
#define MAX_RECS     432                     /* 36 h; the phone keeps more */
/* Intervals counted in the summary; up to 10 minutes and a bit covers
 * samples from before 0.4.7, taken every 10 minutes. */
#define MIN_GAP_S    (SAMPLE_S / 2)
#define MAX_GAP_S    1300
/* Every other sample goes to NVS, so a restart loses at most one: 4.3 KB
 * every ten minutes spread over the NVS pages wears them out in about ten
 * years. */
#define SAVE_EVERY   2
#define KEY          "bstats"
#define VERSION      1

enum {
    F_VBUS = 1 << 0,
    F_CHARGING = 1 << 1,
    F_FLIGHT = 1 << 2,
    F_BLE_ON = 1 << 3,
    F_BLE_CONN = 1 << 4,
    F_WIFI = 1 << 5,
};

typedef struct __attribute__((packed)) {
    uint32_t t;        /* Unix time */
    uint16_t mv;
    uint8_t pct;
    uint8_t flags;
    uint16_t screen_s; /* lit since the previous sample */
} rec_t;

typedef struct __attribute__((packed)) {
    uint16_t version, head, count;
    rec_t recs[MAX_RECS];
} store_t;

static store_t s_st;
static SemaphoreHandle_t s_lock;
static uint32_t s_last_screen_s;
static int s_unsaved;

void battstats_save(void)
{
    if (!s_lock) return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    settings_set_blob(KEY, &s_st, sizeof(s_st));
    xSemaphoreGive(s_lock);
    s_unsaved = 0;
}

static void sample(void *arg)
{
    (void)arg;
    power_status_t p;
    power_read(&p);
    if (!p.ok) return;
    uint32_t scr = screen_power_on_seconds();
    wifi_mgr_state_t ws = wifi_mgr_state();
    rec_t r = {
        .t = (uint32_t)time(NULL),
        .mv = (uint16_t)p.battery_mv,
        .pct = (uint8_t)p.battery_percent,
        .flags = (p.vbus_present ? F_VBUS : 0) |
                 (p.charge == POWER_CHG_CHARGING ? F_CHARGING : 0) |
                 (flight_mode_on() ? F_FLIGHT : 0) |
                 (!flight_mode_on() && ble_time_enabled() ? F_BLE_ON : 0) |
                 (ble_time_connected() ? F_BLE_CONN : 0) |
                 (ws == WIFI_MGR_CONNECTED || ws == WIFI_MGR_CONNECTING ? F_WIFI : 0),
        .screen_s = (uint16_t)(scr - s_last_screen_s),
    };
    s_last_screen_s = scr;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_st.recs[s_st.head] = r;
    s_st.head = (s_st.head + 1) % MAX_RECS;
    if (s_st.count < MAX_RECS) s_st.count++;
    xSemaphoreGive(s_lock);
    ESP_LOGI(TAG, "%d %% %d mV%s%s%s%s%s, screen %u s", r.pct, r.mv,
             r.flags & F_VBUS ? " usb" : "", r.flags & F_FLIGHT ? " flight" : "",
             r.flags & F_BLE_ON ? " ble" : "", r.flags & F_BLE_CONN ? "+link" : "",
             r.flags & F_WIFI ? " wifi" : "", (unsigned)r.screen_s);
    if (++s_unsaved >= SAVE_EVERY) battstats_save();
    /* Where the time went since boot, next to the level it cost. */
    static char pm[256];
    if (diag_pm_summary(pm, sizeof(pm))) {
        for (char *c = pm; *c; c++) if (*c == '\n') *c = ';';
        ESP_LOGI(TAG, "%s", pm);
    }
}

void battstats_start(void)
{
    s_lock = xSemaphoreCreateMutex();
    size_t len = sizeof(s_st);
    if (!settings_get_blob(KEY, &s_st, &len) || len != sizeof(s_st) || s_st.version != VERSION ||
        s_st.head >= MAX_RECS || s_st.count > MAX_RECS) {
        memset(&s_st, 0, sizeof(s_st));
        s_st.version = VERSION;
    }
    ESP_LOGI(TAG, "%u samples kept", (unsigned)s_st.count);
    const esp_timer_create_args_t args = { .callback = sample, .name = "battstats" };
    esp_timer_handle_t t;
    if (esp_timer_create(&args, &t) == ESP_OK) {
        esp_timer_start_periodic(t, (uint64_t)SAMPLE_S * 1000000);
    }
}

static battstats_class_t class_of(uint8_t flags)
{
    if (flags & F_WIFI) return BATTSTATS_WIFI;
    if (flags & F_BLE_ON) return BATTSTATS_BLUETOOTH;
    return BATTSTATS_RADIO_OFF;
}

void battstats_summary(battstats_use_t out[BATTSTATS_COUNT])
{
    float hours[BATTSTATS_COUNT] = {0}, drop[BATTSTATS_COUNT] = {0}, screen[BATTSTATS_COUNT] = {0};
    xSemaphoreTake(s_lock, portMAX_DELAY);
    int first = (s_st.head + MAX_RECS - s_st.count) % MAX_RECS;
    for (int i = 1; i < s_st.count; i++) {
        const rec_t *a = &s_st.recs[(first + i - 1) % MAX_RECS];
        const rec_t *b = &s_st.recs[(first + i) % MAX_RECS];
        int32_t dt = (int32_t)(b->t - a->t);
        /* Only plain intervals on battery: no restart, clock change or
         * charging in between, and no gauge jump upwards. */
        if (dt < MIN_GAP_S || dt > MAX_GAP_S) continue;
        if ((a->flags | b->flags) & (F_VBUS | F_CHARGING)) continue;
        if (b->pct > a->pct) continue;
        battstats_class_t c = class_of(b->flags);
        hours[c] += dt / 3600.0f;
        drop[c] += a->pct - b->pct;
        screen[c] += b->screen_s / 60.0f;
    }
    xSemaphoreGive(s_lock);
    for (int c = 0; c < BATTSTATS_COUNT; c++) {
        out[c].hours = hours[c];
        out[c].percent_per_hour = hours[c] > 0 ? drop[c] / hours[c] : 0;
        out[c].screen_min_per_hour = hours[c] > 0 ? screen[c] / hours[c] : 0;
    }
}

size_t battstats_export(unsigned start, unsigned max, uint8_t *buf, size_t len)
{
    if (len < 4) return 0;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    unsigned count = s_st.count;
    unsigned first = (s_st.head + MAX_RECS - count) % MAX_RECS;
    buf[0] = count & 0xFF; buf[1] = count >> 8;
    buf[2] = start & 0xFF; buf[3] = (start >> 8) & 0xFF;
    size_t n = 4;
    for (unsigned i = start; i < count && i - start < max && n + sizeof(rec_t) <= len; i++) {
        memcpy(buf + n, &s_st.recs[(first + i) % MAX_RECS], sizeof(rec_t));
        n += sizeof(rec_t);
    }
    xSemaphoreGive(s_lock);
    return n;
}
