/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Flight mode: no radio at all, for the longest battery life. Bluetooth is
 * never started (so the BLE controller can't keep the crystal up in light
 * sleep) and Wi-Fi stays off. The Wi-Fi and Bluetooth settings themselves
 * are left as they are and apply again when flight mode is switched off.
 * Kept in NVS. */

/* Read the setting; call once at boot, after settings_init(). */
void flight_mode_init(void);

bool flight_mode_on(void);

/* On: saved, then the watch restarts without its radios. Off: saved, and
 * Bluetooth and the Wi-Fi mode come back at once. LVGL task only. */
void flight_mode_set(bool on);

#ifdef __cplusplus
}
#endif
