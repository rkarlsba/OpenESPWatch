/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * Weather forecast pushed by the phone app (data from MET Norway, the
 * source behind yr.no). The watch has no GPS and Wi-Fi is usually off, so
 * the phone fetches the forecast for its own position and writes a compact
 * text form over BLE (characteristic 7a3f0008), at most 512 bytes:
 *
 *   place=Oslo
 *   loc=<lat>|<lon>               (optional; lets the watch fetch on Wi-Fi)
 *   updated=<unix time>
 *   now=<temp x10>|<symbol_code>|<wind m/s x10>|<precip mm x10>
 *   h=<unix>|<temp x10>|<symbol_code>|<precip x10>         (up to 8)
 *   d=<unix midnight>|<min x10>|<max x10>|<symbol_code>|<precip x10>  (up to 5)
 *
 * The raw payload is saved in NVS so the forecast survives a reboot.
 *
 * A place picked on the watch (weather app, long press) is fixed: it is
 * saved in NVS ("wx_place" = "lat|lon|name"), the watch fetches for it,
 * the phone app reads it from the settings characteristic, and forecasts
 * for any other position are refused.
 */

#include "weather.h"

#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_log.h"

#include "settings.h"

static const char *TAG = "weather";

#define MAX_PAYLOAD 512

static SemaphoreHandle_t s_lock;
static weather_t s_wx;
static atomic_uint s_gen = 0;

/* Fixed place chosen on the watch; empty name = follow the phone. */
static char s_fix_name[40];
static float s_fix_lat, s_fix_lon;

/* Phone position, newest from the app; used when the place isn't fixed. */
static char s_phone_name[40];
static float s_phone_lat, s_phone_lon;
static bool s_phone_ok;

/* A forecast within this many degrees counts as the same place. */
#define SAME_PLACE_DEG 0.05f

wx_icon_t weather_icon_for_symbol(const char *sym)
{
    bool night = strstr(sym, "_night") != NULL;
    if (strstr(sym, "thunder")) return WX_THUNDER;
    if (strstr(sym, "sleet")) return WX_SLEET;
    if (strstr(sym, "snow")) return WX_SNOW;
    if (strstr(sym, "rain")) return WX_RAIN;
    if (strstr(sym, "fog")) return WX_FOG;
    if (strstr(sym, "partlycloudy") || strstr(sym, "fair")) return night ? WX_PARTLY_NIGHT : WX_PARTLY_DAY;
    if (strstr(sym, "cloudy")) return WX_CLOUDY;
    if (strstr(sym, "clearsky")) return night ? WX_CLEAR_NIGHT : WX_CLEAR_DAY;
    return WX_CLOUDY;
}

/* Splits `line` at '|' into up to n fields (in place). */
static int fields(char *line, char **out, int n)
{
    int i = 0;
    char *save = NULL;
    for (char *f = strtok_r(line, "|", &save); f && i < n; f = strtok_r(NULL, "|", &save)) {
        out[i++] = f;
    }
    return i;
}

static bool parse(const char *payload, size_t len, weather_t *wx)
{
    char buf[MAX_PAYLOAD + 1];
    if (len > MAX_PAYLOAD) {
        return false;
    }
    memcpy(buf, payload, len);
    buf[len] = '\0';
    memset(wx, 0, sizeof(*wx));

    char *save = NULL;
    for (char *line = strtok_r(buf, "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
        char *eq = strchr(line, '=');
        if (!eq) {
            continue;
        }
        *eq = '\0';
        char *key = line, *val = eq + 1, *f[5];
        if (strcmp(key, "place") == 0) {
            strlcpy(wx->place, val, sizeof(wx->place));
        } else if (strcmp(key, "loc") == 0 && fields(val, f, 2) == 2) {
            wx->lat = strtof(f[0], NULL);
            wx->lon = strtof(f[1], NULL);
            wx->has_loc = true;
        } else if (strcmp(key, "updated") == 0) {
            wx->updated = strtoll(val, NULL, 10);
        } else if (strcmp(key, "now") == 0 && fields(val, f, 4) == 4) {
            wx->temp10 = atoi(f[0]);
            wx->icon = weather_icon_for_symbol(f[1]);
            wx->wind10 = atoi(f[2]);
            wx->precip10 = atoi(f[3]);
            wx->valid = true;
        } else if (strcmp(key, "h") == 0 && wx->nhours < WX_MAX_HOURS && fields(val, f, 4) == 4) {
            wx_hour_t *h = &wx->hours[wx->nhours++];
            h->t = strtoll(f[0], NULL, 10);
            h->temp10 = atoi(f[1]);
            h->icon = weather_icon_for_symbol(f[2]);
            h->precip10 = atoi(f[3]);
        } else if (strcmp(key, "d") == 0 && wx->ndays < WX_MAX_DAYS && fields(val, f, 5) == 5) {
            wx_day_t *d = &wx->days[wx->ndays++];
            d->t = strtoll(f[0], NULL, 10);
            d->min10 = atoi(f[1]);
            d->max10 = atoi(f[2]);
            d->icon = weather_icon_for_symbol(f[3]);
            d->precip10 = atoi(f[4]);
        }
    }
    return wx->valid;
}

void weather_init(void)
{
    s_lock = xSemaphoreCreateMutex();
    char fix[64];
    size_t flen = sizeof(fix) - 1;
    if (settings_get_blob("wx_place", fix, &flen)) {
        fix[flen] = '\0';
        char *f[3];
        if (fields(fix, f, 3) == 3) {
            s_fix_lat = strtof(f[0], NULL);
            s_fix_lon = strtof(f[1], NULL);
            strlcpy(s_fix_name, f[2], sizeof(s_fix_name));
            ESP_LOGI(TAG, "fixed place %s", s_fix_name);
        }
    }
    flen = sizeof(fix) - 1;
    if (settings_get_blob("wx_phone", fix, &flen)) {
        fix[flen] = '\0';
        char *f[3];
        if (fields(fix, f, 3) == 3) {
            s_phone_lat = strtof(f[0], NULL);
            s_phone_lon = strtof(f[1], NULL);
            strlcpy(s_phone_name, f[2], sizeof(s_phone_name));
            s_phone_ok = true;
        }
    }
    char buf[MAX_PAYLOAD];
    size_t len = sizeof(buf);
    if (settings_get_blob("wx", buf, &len)) {
        weather_t wx;
        if (parse(buf, len, &wx)) {
            s_wx = wx;
            ESP_LOGI(TAG, "loaded forecast for %s", wx.place);
        }
    }
}

bool weather_set(const char *payload, size_t len)
{
    weather_t wx;
    if (!parse(payload, len, &wx)) {
        ESP_LOGW(TAG, "bad forecast payload (%u bytes)", (unsigned)len);
        return false;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool other = s_fix_name[0] && (!wx.has_loc || fabsf(wx.lat - s_fix_lat) > SAME_PLACE_DEG ||
                                   fabsf(wx.lon - s_fix_lon) > SAME_PLACE_DEG);
    if (!other) {
        s_wx = wx;
    }
    xSemaphoreGive(s_lock);
    if (other) {
        ESP_LOGW(TAG, "forecast for %s refused: place fixed to %s", wx.place, s_fix_name);
        return false;
    }
    settings_set_blob("wx", payload, len);
    atomic_fetch_add(&s_gen, 1);
    ESP_LOGI(TAG, "forecast for %s: %d.%d C, %d h, %d days", wx.place, wx.temp10 / 10,
             abs(wx.temp10 % 10), wx.nhours, wx.ndays);
    return true;
}

void weather_get(weather_t *out)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    *out = s_wx;
    xSemaphoreGive(s_lock);
}

bool weather_location(float *lat, float *lon, char *place, size_t len)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (s_fix_name[0]) {
        *lat = s_fix_lat;
        *lon = s_fix_lon;
        if (place) strlcpy(place, s_fix_name, len);
        xSemaphoreGive(s_lock);
        return true;
    }
    if (s_phone_ok) {
        *lat = s_phone_lat;
        *lon = s_phone_lon;
        if (place) strlcpy(place, s_phone_name, len);
        xSemaphoreGive(s_lock);
        return true;
    }
    bool ok = s_wx.has_loc;
    if (ok) {
        *lat = s_wx.lat;
        *lon = s_wx.lon;
        if (place) strlcpy(place, s_wx.place, len);
    }
    xSemaphoreGive(s_lock);
    return ok;
}

/* Recent places: NVS blob "wx_recent", lines "lat|lon|name|region". */
#define RECENT_BUF (WEATHER_RECENT_MAX * 100 + 1)

/* Buffers are allocated per call: recents are only touched when the
 * place picker opens or a place is picked. */
int weather_recent(weather_place_t *out, int max)
{
    char *buf = malloc(RECENT_BUF);
    if (!buf) return 0;
    size_t len = RECENT_BUF - 1;
    if (!settings_get_blob("wx_recent", buf, &len)) {
        free(buf);
        return 0;
    }
    buf[len] = '\0';
    int n = 0;
    char *save = NULL;
    for (char *line = strtok_r(buf, "\n", &save); line && n < max; line = strtok_r(NULL, "\n", &save)) {
        char *f[4];
        int k = fields(line, f, 4);
        if (k < 3) continue;
        weather_place_t *p = &out[n++];
        p->lat = strtof(f[0], NULL);
        p->lon = strtof(f[1], NULL);
        strlcpy(p->name, f[2], sizeof(p->name));
        strlcpy(p->region, k > 3 ? f[3] : "", sizeof(p->region));
    }
    free(buf);
    return n;
}

static void clean(char *s)
{
    for (; *s; s++) {
        if (*s == '|' || *s == '\n') *s = ' ';
    }
}

void weather_recent_add(const weather_place_t *p)
{
    weather_place_t *old = malloc(sizeof(weather_place_t) * WEATHER_RECENT_MAX);
    char *buf = malloc(RECENT_BUF);
    if (!old || !buf) {
        free(old);
        free(buf);
        return;
    }
    int n = weather_recent(old, WEATHER_RECENT_MAX);
    weather_place_t first = *p;
    clean(first.name);
    clean(first.region);
    int len = snprintf(buf, RECENT_BUF, "%.4f|%.4f|%s|%s\n", first.lat, first.lon, first.name, first.region);
    int kept = 1;
    for (int i = 0; i < n && kept < WEATHER_RECENT_MAX; i++) {
        if (fabsf(old[i].lat - p->lat) < 0.001f && fabsf(old[i].lon - p->lon) < 0.001f) continue;
        int k = snprintf(buf + len, RECENT_BUF - len, "%.4f|%.4f|%s|%s\n", old[i].lat, old[i].lon,
                         old[i].name, old[i].region);
        if (k < 0 || len + k >= RECENT_BUF) break;
        len += k;
        kept++;
    }
    settings_set_blob("wx_recent", buf, len);
    free(old);
    free(buf);
}

void weather_set_phone_location(float lat, float lon, const char *name)
{
    char blob[64];
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_phone_lat = lat;
    s_phone_lon = lon;
    strlcpy(s_phone_name, name ? name : "", sizeof(s_phone_name));
    clean(s_phone_name);
    s_phone_ok = true;
    snprintf(blob, sizeof(blob), "%.4f|%.4f|%s", lat, lon, s_phone_name);
    xSemaphoreGive(s_lock);
    settings_set_blob("wx_phone", blob, strlen(blob));
}

bool weather_phone_location(float *lat, float *lon, char *name, size_t len)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool ok = s_phone_ok;
    if (ok) {
        if (lat) *lat = s_phone_lat;
        if (lon) *lon = s_phone_lon;
        if (name) strlcpy(name, s_phone_name, len);
    }
    xSemaphoreGive(s_lock);
    return ok;
}

bool weather_fixed_place(char *name, size_t len, float *lat, float *lon)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool ok = s_fix_name[0] != '\0';
    if (ok) {
        if (name) strlcpy(name, s_fix_name, len);
        if (lat) *lat = s_fix_lat;
        if (lon) *lon = s_fix_lon;
    }
    xSemaphoreGive(s_lock);
    return ok;
}

void weather_set_place(const char *name, float lat, float lon)
{
    char blob[64] = "";
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (name && name[0]) {
        /* '|' separates the fields; keep it out of the name. */
        strlcpy(s_fix_name, name, sizeof(s_fix_name));
        for (char *c = s_fix_name; *c; c++) {
            if (*c == '|' || *c == '\n') *c = ' ';
        }
        s_fix_lat = lat;
        s_fix_lon = lon;
        snprintf(blob, sizeof(blob), "%.4f|%.4f|%s", lat, lon, s_fix_name);
    } else {
        s_fix_name[0] = '\0';
    }
    /* Old data is for another place: make the next fetch happen now. */
    s_wx.updated = 0;
    xSemaphoreGive(s_lock);
    settings_set_blob("wx_place", blob, strlen(blob));
    atomic_fetch_add(&s_gen, 1);
    ESP_LOGI(TAG, "place -> %s", name && name[0] ? name : "(phone)");
}

uint32_t weather_generation(void)
{
    return atomic_load(&s_gen);
}
