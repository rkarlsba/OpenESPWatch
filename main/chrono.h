/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

#include <stdbool.h>
#include <stdint.h>

/*
 * Alarms, the countdown timer and the hourly chime: the parts that must
 * go off with the app closed and the screen dark. Checked from an LVGL
 * timer; ringing wakes the screen, shows a full-screen card over
 * everything and beeps until stopped (or a minute has passed).
 * Call from the LVGL task.
 */

#define CHRONO_ALARMS 3

typedef enum { ALARM_ONCE, ALARM_DAILY, ALARM_WEEKDAYS, ALARM_REPEAT_COUNT } alarm_repeat_t;

typedef struct {
    uint8_t hour, min;
    uint8_t repeat;      /* alarm_repeat_t */
    bool on;
} alarm_t;

void chrono_init(void);

alarm_t chrono_alarm(int i);
void chrono_set_alarm(int i, alarm_t a);
bool chrono_any_alarm(void);
bool chrono_chime(void);
void chrono_set_chime(bool on);

/* Countdown: start with a length, pause/resume, reset. */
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
