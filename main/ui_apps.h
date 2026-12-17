/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

#include <stdbool.h>

#include "lvgl.h"
#include "i18n.h"

/* Padding that keeps the first line of a full-screen view clear of the
 * display's rounded corners (radius about 75 px). */
#define UI_PAD_TOP 28
#define UI_PAD_HOR 30
/* The status line over the app list and the apps (status_bar.h); their
 * content starts below it, and ends this far above the bottom edge so a
 * scrolling list stays out of the lower corners. */
#define UI_STATUS_H   44
#define UI_APP_TOP    (UI_STATUS_H + 8)
#define UI_PAD_BOTTOM 36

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
    /* Optional: true while the screen must stay on (a game in play). */
    bool (*keep_awake)(void);
    /* Uses the whole screen: no status line over it. */
    bool no_status_bar;
} watch_app_t;

/* Create the (hidden) app list. Call with the display lock held. */
void ui_apps_create(void);

/* Open an app directly (e.g. Messages from a notification). */
void ui_apps_open(const watch_app_t *app);

/* Open an app sliding in from the left (side -1, the messages panel) or
 * the right (+1, like the app list); back is a swipe the other way. */
void ui_apps_open_side(const watch_app_t *app, int side);
int ui_apps_side(void);

/* The open app wants the screen kept on. */
bool ui_apps_keep_awake(void);
extern const watch_app_t app_messages;
extern const watch_app_t app_alarm;

/* Show the app list (swipe right from the watch face). */
void ui_apps_show(void);

/* True while the list or an app is on screen. */
bool ui_apps_is_open(void);

/* Close any app and the list (back to the watch face). */
void ui_apps_close_all(void);

/* The list or an app that wants the status line is on screen. */
bool ui_apps_status_bar_wanted(void);

/* Offer a swipe to the running app first; true if it consumed it. */
bool ui_apps_gesture(lv_dir_t dir);

/* Swipe left: close the running app, or the list if no app is open. */
void ui_apps_back(void);

#ifdef __cplusplus
}
#endif
