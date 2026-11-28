/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Weather icon categories, derived from MET Norway symbol codes. */
typedef enum {
    WX_CLEAR_DAY, WX_CLEAR_NIGHT, WX_PARTLY_DAY, WX_PARTLY_NIGHT, WX_CLOUDY,
    WX_FOG, WX_RAIN, WX_SLEET, WX_SNOW, WX_THUNDER, WX_ICON_COUNT
} wx_icon_t;

#define WX_MAX_HOURS 8
#define WX_MAX_DAYS  5

typedef struct {
    time_t t;
    int temp10;      /* °C x 10 */
    int precip10;    /* mm x 10 */
    wx_icon_t icon;
} wx_hour_t;

typedef struct {
    time_t t;        /* local midnight */
    int min10, max10, precip10;
    wx_icon_t icon;
} wx_day_t;

typedef struct {
    bool valid;
    char place[40];
    bool has_loc;
    float lat, lon;
    time_t updated;
    int temp10, wind10, precip10;
    wx_icon_t icon;
    int nhours, ndays;
    wx_hour_t hours[WX_MAX_HOURS];
    wx_day_t days[WX_MAX_DAYS];
} weather_t;

/* Load the last forecast saved in NVS. */
void weather_init(void);

/* Parse and store a forecast written by the phone app (see weather.c for
 * the format). Returns false if it can't be parsed. Any task. */
bool weather_set(const char *payload, size_t len);

/* Copy of the current forecast. */
void weather_get(weather_t *out);

/* Position of the last forecast (from the phone or IP lookup). */
bool weather_location(float *lat, float *lon, char *place, size_t len);

/* A place: name plus the region (or country) to tell namesakes apart. */
typedef struct {
    char name[40];
    char region[40];
    float lat, lon;
} weather_place_t;

/* Places picked before, newest first; returns the count. */
#define WEATHER_RECENT_MAX 8
int weather_recent(weather_place_t *out, int max);
void weather_recent_add(const weather_place_t *p);

/* The phone's last position (sent by the app as "phone_loc"). */
void weather_set_phone_location(float lat, float lon, const char *name);
bool weather_phone_location(float *lat, float *lon, char *name, size_t len);

/* Place fixed on the watch, if any (false = follows the phone). */
bool weather_fixed_place(char *name, size_t len, float *lat, float *lon);

/* Fix the forecast to a place (name NULL or "" = follow the phone again).
 * Persists, and makes the next fetch happen right away. Any task. */
void weather_set_place(const char *name, float lat, float lon);

/* Increments when a new forecast arrives or the place changes. */
uint32_t weather_generation(void);

wx_icon_t weather_icon_for_symbol(const char *symbol_code);

#ifdef __cplusplus
}
#endif
