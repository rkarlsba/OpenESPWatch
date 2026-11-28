/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Start a background forecast fetch over Wi-Fi unless the current one is
 * younger than 30 minutes or a fetch is already running. Any task. */
void wx_fetch_kick(void);

/* True while a fetch is in progress. */
bool wx_fetch_busy(void);

/* Fetch now regardless of age, joining the saved network for a moment if
 * Wi-Fi is off. Used after the place changes. Any task. */
void wx_fetch_now(void);

/* Place search, over Wi-Fi (joined for a moment if needed). */
#define WX_SEARCH_MAX 8

typedef struct {
    char name[40];
    char detail[84];     /* "region, country" */
    float lat, lon;
} wx_place_t;

typedef enum {
    WX_SEARCH_IDLE = 0,
    WX_SEARCH_BUSY,
    WX_SEARCH_DONE,
    WX_SEARCH_NO_WIFI,   /* no network saved */
    WX_SEARCH_FAILED,
} wx_search_state_t;

void wx_search_start(const char *query);
/* Copies up to max results; *n gets the count. */
wx_search_state_t wx_search_result(wx_place_t *out, int max, int *n);

#ifdef __cplusplus
}
#endif
