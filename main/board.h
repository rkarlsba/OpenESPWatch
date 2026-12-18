/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * What differs between the two watches, from the Waveshare schematics.
 * Everything else (display, touch, I2C, I2S) comes from the board's BSP.
 */
#pragma once

#include "sdkconfig.h"
#include "driver/gpio.h"

#if CONFIG_IDF_TARGET_ESP32S3
/* ESP32-S3-Touch-AMOLED-2.06 */

#define BOARD_BOOT_GPIO      GPIO_NUM_0

/* QMI8658 INT1 on GPIO21 (an RTC GPIO: can wake from deep sleep too). */
#define BOARD_IMU_INT_GPIO   GPIO_NUM_21
#define BOARD_IMU_INT_PIN    1

/* Vibration motor: NPN switch on GPIO18 (active high), motor supply from
 * the PMU's ALDO3. Only if one is fitted to the P1/P2 pads. */
#define BOARD_MOTOR_GPIO     18

#define BOARD_CPU_MAX_MHZ    240

/* Deep sleep: woken by BOOT (low) or the IMU's wake-on-motion line (high),
 * both RTC GPIOs. */
#define BOARD_DEEP_SLEEP     1

/* Pins that keep their configuration in light sleep: BOOT (0), QSPI
 * (4-7, 11, 12), display and touch reset (8, 9), I2C (14, 15), motor (18),
 * IMU INT1 (21), touch INT (38), I2S and amplifier (16, 40-42, 45, 46). */
#define BOARD_SLEEP_HOLD_PINS \
    { 0, 4, 5, 6, 7, 8, 9, 11, 12, 14, 15, 16, 18, 21, 38, 40, 41, 42, 45, 46 }

/* Held at their level through deep sleep: display and touch reset (out of
 * reset), motor and amplifier off. */
#define BOARD_DEEP_HOLD_PINS { 8, 9, 18, 46 }

#elif CONFIG_IDF_TARGET_ESP32C6
/* ESP32-C6-Touch-AMOLED-2.06 */

#define BOARD_BOOT_GPIO      GPIO_NUM_9

/* QMI8658 INT1 and INT2 are on GPIO16 and 17, which are also UART0 TX and
 * RX. TX is the console, so INT2 (on RX, an input) is used. Neither is an
 * LP GPIO, so the IMU can wake the C6 from light sleep but not from deep
 * sleep. */
#define BOARD_IMU_INT_GPIO   GPIO_NUM_17
#define BOARD_IMU_INT_PIN    2

#define BOARD_CPU_MAX_MHZ    160

/* No vibration motor; no deep sleep worth having (see NOTES.md). */
#define BOARD_MOTOR_GPIO     (-1)
#define BOARD_DEEP_SLEEP     0

/* Pins that keep their configuration in light sleep: QSPI (0-5), PA (6),
 * I2C (7, 8), BOOT (9), touch and display reset (10, 11), touch INT (15),
 * IMU INT2 (17), I2S (19-23). */
#define BOARD_SLEEP_HOLD_PINS \
    { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 15, 17, 19, 20, 21, 22, 23 }

#else
#error "Unsupported target: build for esp32s3 or esp32c6"
#endif
