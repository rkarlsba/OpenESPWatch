/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <time.h>

/*
 * Alarms, the countdown timer and the hourly chime: the parts that must
 * go off with the app closed and the screen dark. Checked from an LVGL
 * timer; ringing wakes the screen, shows a full-screen card over
 * everything and beeps until stopped (or a minute has passed).
 * Call from the LVGL task.
 */

#define CHRONO_MAX_ALARMS 12
#define ALARM_EVERY_DAY 0x7F
#define ALARM_MON_FRI 0x3E

typedef struct {
    uint8_t hour, min;
    uint8_t days;        /* bit n = weekday n (0 = Sunday, as tm_wday); 0 = once */
    bool on;
} alarm_t;

void chrono_init(void);

int chrono_alarm_count(void);
alarm_t chrono_alarm(int i);
void chrono_set_alarm(int i, alarm_t a);
int chrono_add_alarm(alarm_t a);        /* index, or -1 when full */
void chrono_delete_alarm(int i);
bool chrono_any_alarm(void);
bool chrono_chime(void);
void chrono_set_chime(bool on);

/* Countdown: start with a length, pause/resume, reset. */
/* Something is going on that a deep sleep would miss: ringing, a timer,
 * a snooze. */
bool chrono_busy(void);
/* Next alarm after now, or 0 for none in the coming week. */
time_t chrono_next_alarm(time_t now);

void chrono_timer_start(uint32_t seconds);
void chrono_timer_pause(void);
void chrono_timer_resume(void);
void chrono_timer_reset(void);
void chrono_timer_add(uint32_t seconds);     /* while running or paused */
bool chrono_timer_running(void);
bool chrono_timer_active(void);         /* running or paused */
uint32_t chrono_timer_left_ms(void);
uint32_t chrono_timer_last(void);       /* last length started, seconds */

/* Rings now (the alarm app's sound test). */
void chrono_test(void);
