#pragma once

#include <stdbool.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Set the timezone and seed the system clock from the PCF85063 RTC.
 * Call once at boot, before anything reads the time. */
void clock_init(void);

/* Set system time and RTC from local wall-clock time (e.g. BLE CTS). */
void clock_set_local(int year, int month, int day,
                     int hour, int minute, int second);

/* Read the PCF85063 directly (UTC). False if missing or not running. */
bool clock_rtc_read(struct tm *utc);

/* Copy the current system time into the RTC (e.g. after SNTP sync). */
void clock_rtc_store_now(void);

#ifdef __cplusplus
}
#endif
