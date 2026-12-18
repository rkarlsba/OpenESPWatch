/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * Watch face manager: owns a full-screen container at the bottom of the
 * screen's z-order, builds the face chosen in settings into it, and feeds
 * it the local time once per second. Switching faces (from the menu or
 * over BLE) is picked up from settings_generation() in the LVGL task.
 */

#include "watch_face.h"

#include <string.h>
#include <time.h>

#include "esp_log.h"

#include "faces/face.h"
#include "assets.h"
#include "screen_power.h"
#include "settings.h"
#include "ui_apps.h"
#include "ui_chooser.h"
#include "ui_color.h"

static const char *TAG = "watch_face";

static const face_def_t *const s_faces[] = {
    &face_guilloche,
    &face_sunburst,
    &face_diver,
    &face_pilot,
    &face_bauhaus,
    &face_classic,
    &face_modern,
    &face_nixie,
    &face_lcd,
    &face_led,
    &face_pride,
    &face_pride_digital,
};
#define NFACES (int)(sizeof(s_faces) / sizeof(s_faces[0]))

static lv_obj_t *s_root = NULL;
static const face_def_t *s_cur = NULL;
static char s_cur_palette[16];
static char s_cur_hands[16];
static int s_last_second = -1;
static uint32_t s_gen = 0;

int watch_face_count(void) { return NFACES; }

const char *watch_face_id(int idx)
{
    return (idx >= 0 && idx < NFACES) ? s_faces[idx]->id : s_faces[0]->id;
}

const char *watch_face_name(int idx)
{
    return tr((idx >= 0 && idx < NFACES) ? s_faces[idx]->name : s_faces[0]->name);
}

int watch_face_find(const char *id)
{
    for (int i = 0; id && i < NFACES; i++) {
        if (strcmp(id, s_faces[i]->id) == 0) {
            return i;
        }
    }
    return -1;
}

static void show(const char *id)
{
    int idx = watch_face_find(id);
    const face_def_t *f = s_faces[idx < 0 ? 0 : idx];
    if (f->available && !f->available()) {
        ESP_LOGW(TAG, "face %s lacks assets, using %s", f->id, face_classic.id);
        f = &face_classic;
    }
    /* Rebuild on a palette change too; it swaps the bitmaps. */
    if (f == s_cur && strcmp(s_cur_palette, settings_palette()) == 0 &&
        strcmp(s_cur_hands, settings_hand_color()) == 0) {
        return;
    }
    strlcpy(s_cur_palette, settings_palette(), sizeof(s_cur_palette));
    strlcpy(s_cur_hands, settings_hand_color(), sizeof(s_cur_hands));
    if (s_cur) {
        s_cur->destroy();
    }
    lv_obj_clean(s_root);
    /* The old face's bitmaps go; the new face maps its own in create(). */
    assets_release();
    lv_obj_set_style_bg_color(s_root, lv_color_black(), 0);
    s_cur = f;
    f->create(s_root);
    s_last_second = -1;
    ESP_LOGI(TAG, "face: %s", f->id);
}

static void tick_cb(lv_timer_t *timer);

void watch_face_refresh(void)
{
    s_last_second = -1;
    tick_cb(NULL);
}

static void tick_cb(lv_timer_t *timer)
{
    LV_UNUSED(timer);
    /* Nothing to draw while the screen is dark; catch up when it wakes. */
    if (!screen_power_is_on()) {
        s_last_second = -1;
        return;
    }
    uint32_t gen = settings_generation();
    if (gen != s_gen) {
        s_gen = gen;
        show(settings_face());
    }
    time_t now = time(NULL);
    struct tm t;
    localtime_r(&now, &t);
    if (t.tm_sec != s_last_second) {
        s_last_second = t.tm_sec;
        s_cur->update(&t);
    }
}

static void face_pick(int i)
{
    settings_set_face(watch_face_id(i));
}

/* A tap on the face opens the alarms. */
static void click_cb(lv_event_t *e)
{
    (void)e;
    ui_apps_open(&app_alarm);
}

/* Held in the chooser: that face, then its dial colour. */
static void face_hold(int i)
{
    settings_set_face(watch_face_id(i));
    const face_def_t *f = s_faces[i < 0 || i >= NFACES ? 0 : i];
    if (f->options) f->options();
    else ui_color_choose();
}

/* Press and hold the face to choose another; hold one in the list to pick
 * its dial colour too. */
static void long_press_cb(lv_event_t *e)
{
    (void)e;
    ui_chooser_show(tr(S_WATCH_FACE), NFACES, watch_face_name, NULL, watch_face_find(settings_face()), face_pick);
    ui_chooser_on_hold(face_hold);
}

void watch_face_create(void)
{
    if (s_root) {
        return;
    }
    s_root = lv_obj_create(lv_screen_active());
    lv_obj_remove_style_all(s_root);
    lv_obj_set_size(s_root, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_opa(s_root, LV_OPA_COVER, 0);
    lv_obj_remove_flag(s_root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(s_root, long_press_cb, LV_EVENT_LONG_PRESSED, NULL);
    lv_obj_add_event_cb(s_root, click_cb, LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_move_background(s_root);

    s_gen = settings_generation();
    show(settings_face());
    tick_cb(NULL);
    lv_timer_create(tick_cb, 250, NULL);
}
