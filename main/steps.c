/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * Step counter (steps.h). The magnitude of the acceleration, less its slow
 * average, swings by roughly ±0.2 g with every step. A step is a peak
 * above THRESH_G after the signal was below zero, 0.25–2 s after the last.
 * Steps only count once STREAK of them came in a row, so tapping, typing
 * or a bump in the car doesn't add up.
 */

#include "steps.h"

#include <math.h>
#include <stdatomic.h>
#include <time.h>

#include "esp_log.h"

#include "settings.h"

static const char *TAG = "steps";

#define THRESH_G       0.12f
#define MIN_GAP_MS     250
#define MAX_GAP_MS     2000
#define STREAK         6
#define SAVE_EVERY     200

typedef struct {
    int32_t day;       /* days since 1970, local */
    uint32_t today, yesterday;
} saved_t;

static saved_t s_st;
static atomic_uint s_today, s_yesterday;
static float s_avg = 1.0f;
static bool s_below = true;
static int64_t s_last_ms;
static int s_streak;
static uint32_t s_unsaved;

static int32_t local_day(void)
{
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    if (tm.tm_year + 1900 < 2024) return -1;          /* no time yet */
    /* Local noon of today, in days: consecutive across months and DST. */
    tm.tm_hour = 12;
    tm.tm_min = tm.tm_sec = 0;
    tm.tm_isdst = -1;
    return (int32_t)(mktime(&tm) / 86400);
}

void steps_save(void)
{
    s_st.today = atomic_load(&s_today);
    s_st.yesterday = atomic_load(&s_yesterday);
    settings_set_blob("steps", &s_st, sizeof(s_st));
    s_unsaved = 0;
}

/* A new day: today's steps become yesterday's. */
static void roll(void)
{
    int32_t d = local_day();
    if (d < 0 || d == s_st.day) return;
    uint32_t t = atomic_load(&s_today);
    atomic_store(&s_yesterday, d == s_st.day + 1 ? t : 0);
    atomic_store(&s_today, 0);
    s_st.day = d;
    steps_save();
}

void steps_init(void)
{
    size_t len = sizeof(s_st);
    if (!settings_get_blob("steps", &s_st, &len) || len != sizeof(s_st)) {
        s_st = (saved_t){ .day = -1 };
    }
    atomic_store(&s_today, s_st.today);
    atomic_store(&s_yesterday, s_st.yesterday);
    roll();
    ESP_LOGI(TAG, "%lu steps today", (unsigned long)atomic_load(&s_today));
}

void steps_sample(float x, float y, float z, int64_t now_ms)
{
    float m = sqrtf(x * x + y * y + z * z);
    s_avg += (m - s_avg) * 0.05f;
    float v = m - s_avg;
    if (v < 0) {
        s_below = true;
        return;
    }
    if (!s_below || v < THRESH_G) return;
    s_below = false;
    int64_t gap = now_ms - s_last_ms;
    s_last_ms = now_ms;
    if (gap < MIN_GAP_MS) return;
    if (gap > MAX_GAP_MS) {
        s_streak = 1;
        return;
    }
    roll();
    if (++s_streak < STREAK) return;
    /* The streak itself counts too, once it is one. */
    uint32_t add = s_streak == STREAK ? STREAK : 1;
    atomic_fetch_add(&s_today, add);
    if ((s_unsaved += add) >= SAVE_EVERY) steps_save();
}

uint32_t steps_today(void)
{
    roll();
    return atomic_load(&s_today);
}

uint32_t steps_yesterday(void)
{
    return atomic_load(&s_yesterday);
}
