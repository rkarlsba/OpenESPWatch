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
#include "freertos/FreeRTOS.h"

#include "settings.h"

static const char *TAG = "steps";

#define THRESH_G       0.12f
#define MIN_GAP_MS     250
#define MAX_GAP_MS     2000
#define STREAK         6
#define SAVE_EVERY     200

typedef struct {
    int32_t day;       /* days since 1970, local */
    uint32_t today;
    uint32_t past[STEPS_DAYS];   /* [0] yesterday, [1] the day before, ... */
} saved_t;

typedef struct {       /* before 0.4.4 */
    int32_t day;
    uint32_t today, yesterday;
} saved_v1_t;

static saved_t s_st;
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static atomic_uint s_today;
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
    saved_t copy;
    taskENTER_CRITICAL(&s_mux);
    s_st.today = atomic_load(&s_today);
    copy = s_st;
    taskEXIT_CRITICAL(&s_mux);
    settings_set_blob("steps", &copy, sizeof(copy));
    s_unsaved = 0;
}

/* A new day: today's steps move into the past, days without any (the
 * watch was off) as zero. */
static void roll(void)
{
    int32_t d = local_day();
    if (d < 0 || d == s_st.day) return;
    taskENTER_CRITICAL(&s_mux);
    if (d != s_st.day) {
        int32_t gap = d - s_st.day;
        if (s_st.day < 0 || gap <= 0 || gap > STEPS_DAYS + 1) gap = STEPS_DAYS + 1;   /* start over */
        uint32_t t = atomic_load(&s_today);
        for (int i = STEPS_DAYS - 1; i >= 0; i--) {
            int from = i - gap;
            s_st.past[i] = from >= 0 ? s_st.past[from] : from == -1 ? t : 0;
        }
        atomic_store(&s_today, 0);
        s_st.day = d;
    }
    taskEXIT_CRITICAL(&s_mux);
    steps_save();
}

void steps_init(void)
{
    size_t len = sizeof(s_st);
    if (!settings_get_blob("steps", &s_st, &len) || len != sizeof(s_st)) {
        saved_v1_t v1;
        len = sizeof(v1);
        s_st = (saved_t){ .day = -1 };
        if (settings_get_blob("steps", &v1, &len) && len == sizeof(v1)) {
            s_st.day = v1.day;
            s_st.today = v1.today;
            s_st.past[0] = v1.yesterday;
        }
    }
    atomic_store(&s_today, s_st.today);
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
    return steps_day(1);
}

uint32_t steps_day(int ago)
{
    if (ago <= 0) return steps_today();
    if (ago > STEPS_DAYS) return 0;
    roll();
    taskENTER_CRITICAL(&s_mux);
    uint32_t v = s_st.past[ago - 1];
    taskEXIT_CRITICAL(&s_mux);
    return v;
}
