/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    UNITS_AUTO = 0,   /* follow the language: en-US -> US, en -> UK, else metric */
    UNITS_METRIC,     /* °C, m/s, mm */
    UNITS_UK,         /* °C, mph, mm */
    UNITS_US,         /* °F, mph, in */
    UNITS_COUNT
} units_t;

/* Load the setting (call after settings_init). */
void units_init(void);

units_t units_setting(void);
void units_set(units_t u);
const char *units_id(units_t u);   /* "auto", "metric", "uk", "us" */
int units_find(const char *id);    /* -1 if unknown */

/* The units actually used (UNITS_AUTO resolved). */
units_t units_effective(void);

/* Formatting helpers; inputs in tenths of °C, m/s and mm. */
int units_temp(int c10);                                 /* whole degrees */
const char *units_temp_unit(void);                       /* "°C" or "°F" */
void units_wind(char *out, size_t len, int ms10);        /* "4 m/s", "9 mph" */
void units_precip(char *out, size_t len, int mm10);      /* "1.2 mm", "0.05 in" */
const char *units_summary(void);                         /* "°C · m/s · mm" */

#ifdef __cplusplus
}
#endif
