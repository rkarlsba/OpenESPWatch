#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Start the screen-power manager. Turns the display off after
 * CONFIG_WATCH_SCREEN_TIMEOUT_S without touch, and back on on touch.
 * Call with the display lock held. */
void screen_power_init(void);

typedef enum {
    SCREEN_OFF_ALWAYS = 0,      /* turn off after the timeout */
    SCREEN_OFF_ON_BATTERY,      /* stay on while on USB power */
    SCREEN_OFF_NEVER,
    SCREEN_OFF_MODE_COUNT
} screen_off_mode_t;

void screen_power_set_mode(screen_off_mode_t mode);
screen_off_mode_t screen_power_mode(void);

/* Turn the screen off now (e.g. PWR key). Safe from any task. */
void screen_power_sleep(void);

/* Request the screen on and restart the timeout. Safe from any task. */
void screen_power_wake(void);

/* Wrist raise: screen on with the short glance timeout until touched. */
void screen_power_glance(void);

/* Wrist turned away: screen off unless it was just touched or the mode
 * keeps it on. Safe from any task. */
void screen_power_turned_away(void);

/* True while the display is lit. Safe from any task. */
bool screen_power_is_on(void);

/* Seconds the screen has been lit since boot. Any task. */
uint32_t screen_power_on_seconds(void);

/* While held (an alarm ringing), the screen doesn't time out or go dark
 * when the wrist turns away; the PWR key still turns it off. */
void screen_power_hold(bool hold);

/* Seconds without a touch before the screen goes dark (not a glance,
 * which has its own short timeout). Saved by the settings app. */
#define SCREEN_TIMEOUTS { 5, 10, 20, 30 }
void screen_power_set_timeout(int seconds);
int screen_power_timeout(void);

/* Display brightness in percent (5-100). Saved under SCREEN_BRIGHTNESS_KEY
 * (renamed from "bright" when the default went down from 100 %). */
#define SCREEN_BRIGHTNESS_LEVELS { 10, 20, 30, 40, 60, 80, 100 }
#define SCREEN_BRIGHTNESS_DEFAULT 40
#define SCREEN_BRIGHTNESS_KEY "bright2"
void screen_power_set_brightness(int percent);
int screen_power_brightness(void);

#ifdef __cplusplus
}
#endif
