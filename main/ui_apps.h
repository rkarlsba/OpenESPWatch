/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

#include <stdbool.h>

#include "lvgl.h"
#include "i18n.h"

#ifdef __cplusplus
extern "C" {
#endif

/* An app draws into a full-screen container owned by the launcher.
 * close() must drop static object pointers and stop its timers. */
typedef struct {
    i18n_str_t name;
    const lv_image_dsc_t *(*icon)(void);  /* launcher icon, 64x64 */
    void (*open)(lv_obj_t *root);
    void (*close)(void);
    /* Optional: return true to consume a swipe (e.g. steering in a game);
     * unconsumed swipes navigate as usual. */
    bool (*gesture)(lv_dir_t dir);
} watch_app_t;

/* Create the (hidden) app list. Call with the display lock held. */
void ui_apps_create(void);

/* Open an app directly (e.g. Messages from a notification). */
void ui_apps_open(const watch_app_t *app);
extern const watch_app_t app_messages;
extern const watch_app_t app_alarm;

/* Show the app list (swipe right from the watch face). */
void ui_apps_show(void);

/* True while the list or an app is on screen. */
bool ui_apps_is_open(void);

/* Close any app and the list (back to the watch face). */
void ui_apps_close_all(void);

/* Offer a swipe to the running app first; true if it consumed it. */
bool ui_apps_gesture(lv_dir_t dir);

/* Swipe left: close the running app, or the list if no app is open. */
void ui_apps_back(void);

#ifdef __cplusplus
}
#endif
