/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Measurement units for weather (and anything else that shows units). */

#include "units.h"

#include <stdio.h>
#include <string.h>

#include "settings.h"

static units_t s_units = UNITS_AUTO;
static const char *const s_ids[UNITS_COUNT] = { "auto", "metric", "uk", "us" };

void units_init(void)
{
    uint8_t u = UNITS_AUTO;
    size_t len = 1;
    if (settings_get_blob("units", &u, &len) && u < UNITS_COUNT) {
        s_units = u;
    }
}

units_t units_setting(void) { return s_units; }

void units_set(units_t u)
{
    if (u >= UNITS_COUNT) {
        return;
    }
    s_units = u;
    uint8_t b = u;
    settings_set_blob("units", &b, 1);
}

const char *units_id(units_t u) { return u < UNITS_COUNT ? s_ids[u] : s_ids[0]; }

int units_find(const char *id)
{
    for (int i = 0; id && i < UNITS_COUNT; i++) {
        if (strcmp(id, s_ids[i]) == 0) {
            return i;
        }
    }
    return -1;
}

units_t units_effective(void)
{
    if (s_units != UNITS_AUTO) {
        return s_units;
    }
    const char *lang = settings_lang();
    if (strcmp(lang, "en-US") == 0) return UNITS_US;
    /* Languages of Great Britain use miles per hour like British English. */
    if (strcmp(lang, "en") == 0 || strcmp(lang, "sco") == 0 || strcmp(lang, "gd") == 0 ||
        strcmp(lang, "cy") == 0) {
        return UNITS_UK;
    }
    return UNITS_METRIC;
}

int units_temp(int c10)
{
    if (units_effective() == UNITS_US) {
        c10 = c10 * 9 / 5 + 320;
    }
    return (c10 >= 0 ? c10 + 5 : c10 - 5) / 10;
}

const char *units_temp_unit(void)
{
    return units_effective() == UNITS_US ? "°F" : "°C";
}

void units_wind(char *out, size_t len, int ms10)
{
    if (units_effective() == UNITS_METRIC) {
        snprintf(out, len, "%d m/s", (ms10 + 5) / 10);
    } else {
        snprintf(out, len, "%d mph", (ms10 * 2237 / 1000 + 5) / 10);
    }
}

void units_precip(char *out, size_t len, int mm10)
{
    if (units_effective() == UNITS_US) {
        int hundredths = (mm10 * 100 + 127) / 254;
        snprintf(out, len, "%d.%02d in", hundredths / 100, hundredths % 100);
    } else {
        snprintf(out, len, "%d.%d mm", mm10 / 10, mm10 % 10);
    }
}

const char *units_summary(void)
{
    switch (units_effective()) {
    case UNITS_US: return "°F · mph · in";
    case UNITS_UK: return "°C · mph · mm";
    default:       return "°C · m/s · mm";
    }
}
