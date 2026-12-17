/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/* Status line at the top of the app list and the apps: the time in the
 * middle, Bluetooth and Wi-Fi to its left, the battery to its right; kept
 * in the middle, clear of the display's rounded corners. Not shown on the
 * watch face. Create with the display lock held. */
void status_bar_create(void);

/* Bring it in front of a newly opened app or list and update it; it hides
 * itself again when neither is open. LVGL task only. */
void status_bar_raise(void);

/* Hide it now (going back to the watch face). LVGL task only. */
void status_bar_hide(void);

#ifdef __cplusplus
}
#endif
