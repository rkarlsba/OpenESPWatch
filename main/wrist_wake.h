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
    bool armed;           /* watch was turned away; next face-up counts */
    bool facing;          /* screen currently faces up */
} wrist_sample_t;

/* Latest accelerometer sample; false if the IMU isn't running. */
bool wrist_wake_get(wrist_sample_t *out);

#ifdef __cplusplus
}
#endif
