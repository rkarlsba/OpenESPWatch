/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Step counter from the accelerometer samples of the wrist task (about
 * 20 a second while the watch moves). Steps count from local midnight and
 * are kept in NVS, so a restart doesn't lose them. */

/* Load today's count. After settings_init(). */
void steps_init(void);

/* One sample, in g (wrist task). */
void steps_sample(float x, float y, float z, int64_t now_ms);

/* Days kept before today. */
#define STEPS_DAYS 7

/* Steps today, and yesterday's total. Any task. */
uint32_t steps_today(void);
uint32_t steps_yesterday(void);

/* Steps `ago` days back (0 today, up to STEPS_DAYS). Any task. */
uint32_t steps_day(int ago);

/* Save now (before deep sleep or a restart). */
void steps_save(void);

#ifdef __cplusplus
}
#endif
