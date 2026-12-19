/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * App launcher: a full-screen list of watch apps, opened by swiping right
 * on the watch face (it slides in from the left). Each app gets its own
 * full-screen container on top of the list; swiping left goes back
 * (app -> list -> watch face).
 */

#include "ui_apps.h"

#include "esp_log.h"

#include "settings.h"
#include "status_bar.h"
#include "ui_anim.h"
#include "watch_fonts.h"

static const char *TAG = "ui_apps";

extern const watch_app_t app_debug;
extern const watch_app_t app_weather;
extern const watch_app_t app_snake;
extern const watch_app_t app_settings;
extern const watch_app_t app_messages;
extern const watch_app_t app_reader;
extern const watch_app_t app_stopwatch;
extern const watch_app_t app_alarm;
extern const watch_app_t app_steps;
extern const watch_app_t app_about;

static const watch_app_t *const s_apps[] = {
    &app_messages,
    &app_weather,
    &app_reader,
    &app_alarm,
    &app_stopwatch,
    &app_steps,
    &app_snake,
    &app_debug,
    &app_settings,
    &app_about,
};
#define NAPPS (int)(sizeof(s_apps) / sizeof(s_apps[0]))

static lv_obj_t *s_list_root = NULL;
static lv_obj_t *s_title = NULL;
static lv_obj_t *s_list = NULL;
static lv_obj_t *s_app_root = NULL;
static const watch_app_t *s_running = NULL;
/* Which side the open view came in from: +1 the right (the app list and
 * apps), -1 the left (the messages panel). Back is a swipe the other way. */
static int s_side = 1;
static uint32_t s_lang_gen = (uint32_t)-1;

static void close_app(void)
{
    if (!s_running) {
        return;
    }
    s_running->close();
    lv_obj_delete_async(s_app_root);
    s_app_root = NULL;
    s_running = NULL;
}

static void app_click_cb(lv_event_t *e)
{
    ui_apps_open(lv_event_get_user_data(e));
}

void ui_apps_open(const watch_app_t *app)
{
    ui_apps_open_side(app, s_running || ui_apps_is_open() ? s_side : 1);
}

void ui_apps_open_side(const watch_app_t *app, int side)
{
    s_side = side;
    close_app();
    s_app_root = lv_obj_create(lv_screen_active());
    lv_obj_remove_style_all(s_app_root);
    lv_obj_set_size(s_app_root, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(s_app_root, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_app_root, LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(s_app_root, lv_color_white(), 0);
    lv_obj_set_style_text_font(s_app_root, &watch_font_24, 0);
    lv_obj_remove_flag(s_app_root, LV_OBJ_FLAG_SCROLLABLE);
    s_running = app;
    app->open(s_app_root);
    status_bar_raise();
    ui_slide_in(s_app_root, s_side * LV_HOR_RES);
    ESP_LOGI(TAG, "opened %s", tr(app->name));
}

/* Rebuild the list texts (they are translated). */
static void fill_list(void)
{
    lv_label_set_text(s_title, tr(S_APPS));
    lv_obj_clean(s_list);
    for (int i = 0; i < NAPPS; i++) {
        lv_obj_t *btn = lv_list_add_button(s_list, s_apps[i]->icon(), tr(s_apps[i]->name));
        lv_obj_set_height(btn, 84);
        lv_obj_set_style_pad_column(btn, 16, 0);
        lv_obj_set_style_bg_color(btn, lv_color_hex(0x1C1C22), 0);
        lv_obj_set_style_text_color(btn, lv_color_white(), 0);
        lv_obj_add_event_cb(btn, app_click_cb, LV_EVENT_CLICKED, (void *)s_apps[i]);
    }
}

void ui_apps_create(void)
{
    if (s_list_root) {
        return;
    }
    s_list_root = lv_obj_create(lv_screen_active());
    lv_obj_remove_style_all(s_list_root);
    lv_obj_set_size(s_list_root, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(s_list_root, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_list_root, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(s_list_root, 20, 0);
    lv_obj_set_style_pad_hor(s_list_root, UI_PAD_HOR, 0);
    lv_obj_set_style_pad_top(s_list_root, UI_APP_TOP, 0);
    lv_obj_set_style_pad_bottom(s_list_root, UI_PAD_BOTTOM, 0);
    lv_obj_set_style_pad_row(s_list_root, 12, 0);
    lv_obj_set_style_text_font(s_list_root, &watch_font_24, 0);
    lv_obj_set_style_text_color(s_list_root, lv_color_white(), 0);
    lv_obj_set_flex_flow(s_list_root, LV_FLEX_FLOW_COLUMN);
    lv_obj_remove_flag(s_list_root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_list_root, LV_OBJ_FLAG_HIDDEN);

    s_title = lv_label_create(s_list_root);
    lv_obj_set_style_text_font(s_title, &watch_font_32, 0);

    s_list = lv_list_create(s_list_root);
    lv_obj_set_width(s_list, LV_PCT(100));
    lv_obj_set_flex_grow(s_list, 1);
    lv_obj_set_style_bg_opa(s_list, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_list, 0, 0);
    lv_obj_set_style_pad_row(s_list, 8, 0);
}

void ui_apps_show(void)
{
    /* Texts follow the language setting; rebuild when it changed. */
    uint32_t gen = settings_generation();
    if (gen != s_lang_gen) {
        s_lang_gen = gen;
        fill_list();
    }
    lv_obj_remove_flag(s_list_root, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(s_list_root);
    s_side = 1;
    status_bar_raise();
    ui_slide_in(s_list_root, LV_HOR_RES);    /* in from the right */
}

bool ui_apps_is_open(void)
{
    return s_running || (s_list_root && !lv_obj_has_flag(s_list_root, LV_OBJ_FLAG_HIDDEN));
}

void ui_apps_close_all(void)
{
    close_app();
    if (s_list_root) {
        lv_obj_add_flag(s_list_root, LV_OBJ_FLAG_HIDDEN);
    }
    status_bar_hide();
}

bool ui_apps_status_bar_wanted(void)
{
    if (s_running) return !s_running->no_status_bar;
    return ui_apps_is_open();
}

bool ui_apps_gesture(lv_dir_t dir)
{
    return s_running && s_running->gesture && s_running->gesture(dir);
}

void ui_apps_back(void)
{
    if (s_running) {
        /* Stop the app now, let its last frame slide away. */
        s_running->close();
        s_running = NULL;
        ui_slide_out(s_app_root, s_side * LV_HOR_RES, ui_slide_done_delete);
        s_app_root = NULL;
        status_bar_raise();     /* back to the list, or hidden for the face */
    } else if (s_list_root) {
        status_bar_hide();
        ui_slide_out(s_list_root, LV_HOR_RES, ui_slide_done_hide);
    }
}

bool ui_apps_keep_awake(void)
{
    return s_running && s_running->keep_awake && s_running->keep_awake();
}

int ui_apps_side(void)
{
    return s_side;
}
