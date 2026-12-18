/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    POWER_CHG_IDLE,
    POWER_CHG_CHARGING,
    POWER_CHG_DISCHARGING,
} power_charge_t;

typedef struct {
    bool ok;                 /* PMU answered */
    bool battery_present;
    bool vbus_present;       /* USB power */
    power_charge_t charge;
    int battery_percent;     /* fuel gauge, 0-100 */
    int battery_mv;
    int vbus_mv;
    int system_mv;
    float die_temp_c;
} power_status_t;

/* Attach to the AXP2101 on the BSP I2C bus and enable its ADCs. */
void power_init(void);

/* Read the current power status. Safe from any task (I2C is locked). */
void power_read(power_status_t *out);

/* No power saving while on USB power, checked every 2 s: no automatic
 * light sleep, and full APB clock. When the CPU drops to 40 MHz it runs
 * from the crystal and the PLL that USB-Serial/JTAG needs stops, so the
 * serial console goes quiet as soon as the watch idles; ESP-IDF's guard
 * (USJ_NO_AUTO_LS_ON_CONNECTION) covers light sleep only. On USB the
 * battery doesn't matter anyway. */
void power_usb_watch_start(void);

/* The PMU's ALDO3 output at 3.3 V (the S3 board's vibration motor supply). */
void power_aldo3(bool on);

/* PWR key: true after a short press (released within the PMU's long-press
 * time); *held tells whether it is down right now. Clears what it read. */
bool power_key_poll(bool *held);

#ifdef __cplusplus
}
#endif
