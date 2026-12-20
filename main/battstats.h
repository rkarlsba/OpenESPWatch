/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Battery statistics: every 5 minutes the battery level, whether it is on
 * USB or charging, the radio state (flight mode, Bluetooth, Wi-Fi) and how
 * long the screen was lit are recorded. The last 36 hours are kept, in RAM
 * and in NVS (saved every 10 minutes), and the phone app keeps a month, so
 * the use with and without radio can be compared, also between watches. */

/* Load what was saved and start sampling. After power_init() and the clock. */
void battstats_start(void);

typedef enum {
    BATTSTATS_RADIO_OFF,     /* flight mode, or Bluetooth and Wi-Fi off */
    BATTSTATS_BLUETOOTH,     /* Bluetooth on, Wi-Fi off */
    BATTSTATS_WIFI,          /* Wi-Fi on */
    BATTSTATS_COUNT,
} battstats_class_t;

typedef struct {
    float hours;             /* on battery, in this state */
    float percent_per_hour;  /* battery used */
    float screen_min_per_hour;
} battstats_use_t;

/* For the phone app (BLE characteristic ...000c): from sample `start`
 * (0 = oldest), little endian: u16 count, u16 start, then up to `max`
 * records of 10 bytes: u32 Unix time, u16 mV, u8 percent, u8 flags
 * (1 USB, 2 charging, 4 flight mode, 8 Bluetooth on, 16 phone linked,
 * 32 Wi-Fi on), u16 seconds lit since the previous sample. Returns the
 * number of bytes written to buf. */
size_t battstats_export(unsigned start, unsigned max, uint8_t *buf, size_t len);

/* Save to NVS now (before deep sleep). */
void battstats_save(void);

/* Use per radio state, from the recorded samples on battery. */
void battstats_summary(battstats_use_t out[BATTSTATS_COUNT]);

#ifdef __cplusplus
}
#endif
