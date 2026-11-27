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
 */

#include "weather.h"

#include <stdatomic.h>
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
    s_wx = wx;
    xSemaphoreGive(s_lock);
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
    bool ok = s_wx.has_loc;
    if (ok) {
        *lat = s_wx.lat;
        *lon = s_wx.lon;
        if (place) strlcpy(place, s_wx.place, len);
    }
    xSemaphoreGive(s_lock);
    return ok;
}

uint32_t weather_generation(void)
{
    return atomic_load(&s_gen);
}
