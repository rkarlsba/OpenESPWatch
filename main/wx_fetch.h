/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "weather.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Start a background forecast fetch over Wi-Fi unless the current one is
 * younger than 30 minutes or a fetch is already running. Any task. */
void wx_fetch_kick(void);

/* True while a fetch is in progress. */
bool wx_fetch_busy(void);

/* Fetch now regardless of age: asks the phone if its link is up, else
 * joins the saved network for a moment if Wi-Fi is off. Used after the
 * place changes. Any task. */
void wx_fetch_now(void);

/* Place search, over Wi-Fi (joined for a moment if needed). */
#define WX_SEARCH_MAX 8

typedef weather_place_t wx_place_t;

typedef enum {
    WX_SEARCH_IDLE = 0,
    WX_SEARCH_BUSY,
    WX_SEARCH_DONE,
    WX_SEARCH_NO_WIFI,   /* no network saved */
    WX_SEARCH_FAILED,
} wx_search_state_t;

/* Searches through the phone when its link is up (phone_link.c), else
 * over Wi-Fi. Results for an older query are dropped. */
void wx_search_start(const char *query);

/* Places from the phone: "<query>\n" then lines "name|region|lat|lon". */
void wx_search_phone_result(const char *payload, size_t len);
/* Copies up to max results; *n gets the count. */
wx_search_state_t wx_search_result(wx_place_t *out, int max, int *n);

#ifdef __cplusplus
}
#endif
