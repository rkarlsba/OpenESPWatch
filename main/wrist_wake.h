#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Start the QMI8658 wrist-raise detector. Wakes the screen when the watch
 * is turned to face the user. No-op if the IMU is missing or disabled. */
void wrist_wake_start(void);

typedef struct {
    float x, y, z;        /* acceleration in g, Z towards the viewer */
    uint32_t samples;     /* readings since boot */
    uint32_t raises;      /* wrist raises detected since boot */
    uint32_t wom_count;   /* times into wake-on-motion since boot */
    uint8_t wom_pct;      /* share of the time since boot spent in it */
    bool armed;           /* watch was turned away; next face-up counts */
    bool facing;          /* screen currently faces up */
} wrist_sample_t;

/* The IMU waits in wake-on-motion mode and its line is low: motion will
 * raise it (deep sleep wakes on that). */
bool wrist_wake_in_wom(void);

/* Before deep sleep: wake-on-motion with a higher threshold, so only a
 * real pick-up wakes the chip. False if the IMU isn't in WoM or the line
 * isn't idling low. */
bool wrist_wake_deep_sleep_wom(void);

/* The screen came on: leave wake-on-motion waiting and sample again. */
void wrist_wake_screen_on(void);

/* How long the watch has lain still (no motion), in ms; 0 without the IMU. */
uint32_t wrist_wake_still_ms(void);

/* Latest accelerometer sample; false if the IMU isn't running. */
bool wrist_wake_get(wrist_sample_t *out);

#ifdef __cplusplus
}
#endif
