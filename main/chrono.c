/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Alarms, countdown and hourly chime (chrono.h). */

#include "chrono.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "lvgl.h"

#include "beeper.h"
#include "vibrate.h"
#include "i18n.h"
#include "screen_power.h"
#include "settings.h"
#include "watch_fonts.h"

static const char *TAG = "chrono";

#define SNOOZE_S (5 * 60)
#define RING_MS 240000   /* the whole wake-up music */

typedef struct {
    uint8_t n;
    bool chime;
    uint32_t timer_last;
    alarm_t alarms[CHRONO_MAX_ALARMS];
} saved_t;

static saved_t s_cfg = {
    .n = 1,
    .alarms = { { 7, 0, ALARM_MON_FRI, false } },
    .timer_last = 5 * 60,
};

static int64_t s_timer_end_us;      /* running: when it ends */
static uint32_t s_timer_left_ms;    /* paused: what was left */
static bool s_timer_run, s_timer_paused;
static time_t s_snooze_at;
static int s_last_minute = -1;

static lv_obj_t *s_card;
static uint32_t s_ring_tick;
static bool s_ring_snoozable;

static void save(void)
{
    settings_set_blob("chrono2", &s_cfg, sizeof(s_cfg));
}

int chrono_alarm_count(void) { return s_cfg.n; }

alarm_t chrono_alarm(int i) { return s_cfg.alarms[i]; }

void chrono_set_alarm(int i, alarm_t a)
{
    if (i < 0 || i >= s_cfg.n) return;
    s_cfg.alarms[i] = a;
    save();
}

int chrono_add_alarm(alarm_t a)
{
    if (s_cfg.n >= CHRONO_MAX_ALARMS) return -1;
    s_cfg.alarms[s_cfg.n] = a;
    save();
    return s_cfg.n++;
}

void chrono_delete_alarm(int i)
{
    if (i < 0 || i >= s_cfg.n) return;
    memmove(&s_cfg.alarms[i], &s_cfg.alarms[i + 1], (s_cfg.n - i - 1) * sizeof(alarm_t));
    s_cfg.n--;
    save();
}

bool chrono_any_alarm(void)
{
    for (int i = 0; i < s_cfg.n; i++) {
        if (s_cfg.alarms[i].on) return true;
    }
    return s_snooze_at != 0;
}

bool chrono_chime(void) { return s_cfg.chime; }

void chrono_set_chime(bool on)
{
    s_cfg.chime = on;
    save();
}

/* ---------- ringing ---------- */

static void stop_ring(void)
{
    beeper_stop();
    vibrate_stop();
    screen_power_hold(false);
    if (s_card) {
        lv_obj_delete(s_card);
        s_card = NULL;
    }
}

static void stop_cb(lv_event_t *e)
{
    (void)e;
    stop_ring();
}

static void snooze_cb(lv_event_t *e)
{
    (void)e;
    s_snooze_at = time(NULL) + SNOOZE_S;
    stop_ring();
}

static lv_obj_t *card_button(lv_obj_t *parent, const char *text, uint32_t color, lv_event_cb_t cb)
{
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_set_size(b, LV_PCT(100), 72);
    lv_obj_set_style_bg_color(b, lv_color_hex(color), 0);
    lv_obj_set_style_radius(b, 36, 0);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *l = lv_label_create(b);
    lv_obj_set_style_text_font(l, &watch_font_32, 0);
    lv_label_set_text(l, text);
    lv_obj_center(l);
    return b;
}

static void ring(const char *title, bool snoozable, bool music)
{
    ESP_LOGI(TAG, "ringing: %s", title);
    stop_ring();
    s_ring_snoozable = snoozable;
    s_ring_tick = lv_tick_get();
    screen_power_wake(SCREEN_WHY_ALARM);
    screen_power_hold(true);
    if (music) beeper_wake();   /* an alarm (or its test): the music */
    else beeper_alarm();        /* the timer: notes at once */
    vibrate_ring_start();

    s_card = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(s_card);
    lv_obj_set_size(s_card, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_opa(s_card, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(s_card, lv_color_hex(0x0B0B10), 0);
    lv_obj_set_style_pad_hor(s_card, 34, 0);
    lv_obj_set_style_pad_ver(s_card, 40, 0);
    lv_obj_set_style_pad_row(s_card, 16, 0);
    lv_obj_set_flex_flow(s_card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(s_card, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_add_flag(s_card, LV_OBJ_FLAG_CLICKABLE);    /* nothing underneath gets touches */
    lv_obj_remove_flag(s_card, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *bell = lv_label_create(s_card);
    lv_obj_set_style_text_font(bell, &watch_font_32, 0);
    lv_obj_set_style_text_color(bell, lv_color_hex(0xFFC14D), 0);
    lv_label_set_text(bell, LV_SYMBOL_BELL);
    lv_obj_t *t = lv_label_create(s_card);
    lv_obj_set_style_text_font(t, &watch_seg7i_88, 0);
    lv_obj_set_style_text_color(t, lv_color_white(), 0);
    struct tm now;
    time_t tt = time(NULL);
    localtime_r(&tt, &now);
    lv_label_set_text_fmt(t, "%02d:%02d", now.tm_hour, now.tm_min);
    lv_obj_t *l = lv_label_create(s_card);
    lv_obj_set_style_text_font(l, &watch_font_32, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(0xC8C8D0), 0);
    lv_label_set_text(l, title);
    lv_obj_t *gap = lv_obj_create(s_card);
    lv_obj_remove_style_all(gap);
    lv_obj_set_size(gap, 1, 12);
    if (snoozable) card_button(s_card, tr(S_ALARM_SNOOZE), 0x2A2A34, snooze_cb);
    card_button(s_card, tr(S_ALARM_STOP), 0xD9483B, stop_cb);
}

void chrono_test(void)
{
    ring(tr(S_APP_ALARM), false, true);
}

/* ---------- countdown ---------- */

void chrono_timer_start(uint32_t seconds)
{
    s_cfg.timer_last = seconds;
    save();
    s_timer_end_us = esp_timer_get_time() + (int64_t)seconds * 1000000;
    s_timer_run = true;
    s_timer_paused = false;
}

uint32_t chrono_timer_left_ms(void)
{
    if (s_timer_paused) return s_timer_left_ms;
    if (!s_timer_run) return 0;
    int64_t left = s_timer_end_us - esp_timer_get_time();
    return left > 0 ? (uint32_t)(left / 1000) : 0;
}

void chrono_timer_pause(void)
{
    if (!s_timer_run) return;
    s_timer_left_ms = chrono_timer_left_ms();
    s_timer_run = false;
    s_timer_paused = true;
}

void chrono_timer_resume(void)
{
    if (!s_timer_paused) return;
    s_timer_end_us = esp_timer_get_time() + (int64_t)s_timer_left_ms * 1000;
    s_timer_paused = false;
    s_timer_run = true;
}

void chrono_timer_reset(void)
{
    s_timer_run = s_timer_paused = false;
}

void chrono_timer_add(uint32_t seconds)
{
    if (s_timer_paused) s_timer_left_ms += seconds * 1000;
    else if (s_timer_run) s_timer_end_us += (int64_t)seconds * 1000000;
}

bool chrono_timer_running(void) { return s_timer_run; }
bool chrono_timer_active(void) { return s_timer_run || s_timer_paused; }
uint32_t chrono_timer_last(void) { return s_cfg.timer_last; }

/* ---------- the check ---------- */

static void tick(lv_timer_t *t)
{
    (void)t;
    if (s_card && lv_tick_elaps(s_ring_tick) > RING_MS) {
        stop_ring();
    }
    if (s_timer_run && esp_timer_get_time() >= s_timer_end_us) {
        s_timer_run = false;
        ring(tr(S_TIMER_DONE), false, false);
    }
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    if (tm.tm_year + 1900 < 2024) return;     /* no time yet */
    if (s_snooze_at && now >= s_snooze_at) {
        s_snooze_at = 0;
        ring(tr(S_APP_ALARM), true, true);
    }
    int minute = tm.tm_yday * 1440 + tm.tm_hour * 60 + tm.tm_min;
    if (minute == s_last_minute) return;
    bool first = s_last_minute < 0;
    s_last_minute = minute;
    if (first) return;      /* not for the minute we booted in */
    for (int i = 0; i < s_cfg.n; i++) {
        alarm_t *a = &s_cfg.alarms[i];
        if (!a->on || a->hour != tm.tm_hour || a->min != tm.tm_min) continue;
        if (a->days && !(a->days & (1 << tm.tm_wday))) continue;
        if (!a->days) {
            a->on = false;
            save();
        }
        ring(tr(S_APP_ALARM), true, true);
        return;
    }
    if (s_cfg.chime && tm.tm_min == 0 && !s_card) {
        beeper_chime();
    }
}

void chrono_init(void)
{
    saved_t c;
    size_t len = sizeof(c);
    if (settings_get_blob("chrono2", &c, &len) && len == sizeof(c) && c.n <= CHRONO_MAX_ALARMS) {
        s_cfg = c;
    }
    lv_timer_create(tick, 250, NULL);
}

bool chrono_busy(void)
{
    return s_card || s_snooze_at || chrono_timer_active();
}

time_t chrono_next_alarm(time_t now)
{
    time_t best = 0;
    struct tm tm;
    localtime_r(&now, &tm);
    for (int i = 0; i < s_cfg.n; i++) {
        const alarm_t *a = &s_cfg.alarms[i];
        if (!a->on) continue;
        for (int d = 0; d <= 7; d++) {
            struct tm t = tm;
            t.tm_mday += d;
            t.tm_hour = a->hour;
            t.tm_min = t.tm_sec = 0;
            t.tm_min = a->min;
            t.tm_isdst = -1;
            time_t at = mktime(&t);
            if (at <= now) continue;
            struct tm chk;
            localtime_r(&at, &chk);
            if (a->days && !(a->days & (1 << chk.tm_wday))) continue;
            if (!best || at < best) best = at;
            break;
        }
    }
    return best;
}
