/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Quick brightness panel (ui_quick.h), in the dial colour like Messages. */

#include "ui_quick.h"

#include "face.h"
#include "i18n.h"
#include "screen_power.h"
#include "settings.h"
#include "watch_fonts.h"

#define IDLE_CLOSE_MS 4000
#define PANEL_H 170
#define MIN_PERCENT 5

static lv_obj_t *s_root, *s_value;
static lv_timer_t *s_timer;
static int s_saved;

static void set_value_text(void)
{
    lv_label_set_text_fmt(s_value, "%s  %d %%", tr(S_BRIGHTNESS), screen_power_brightness());
}

static void save(void)
{
    uint8_t b = (uint8_t)screen_power_brightness();
    if (b != s_saved) {
        settings_set_blob(SCREEN_BRIGHTNESS_KEY, &b, 1);
        s_saved = b;
    }
}

void ui_quick_close(void)
{
    if (!s_root) return;
    save();
    lv_obj_delete_async(s_root);
    s_root = s_value = NULL;
    if (s_timer) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
}

bool ui_quick_is_open(void)
{
    return s_root != NULL;
}

static void slider_cb(lv_event_t *e)
{
    lv_obj_t *slider = lv_event_get_target(e);
    if (lv_event_get_code(e) == LV_EVENT_VALUE_CHANGED) {
        screen_power_set_brightness(lv_slider_get_value(slider));
        set_value_text();
    } else {
        save();
    }
}

static void backdrop_cb(lv_event_t *e)
{
    (void)e;
    ui_quick_close();
}

static void idle_cb(lv_timer_t *t)
{
    (void)t;
    if (lv_display_get_inactive_time(NULL) > IDLE_CLOSE_MS) ui_quick_close();
}

static void slide_y(void *obj, int32_t v)
{
    lv_obj_set_y(obj, v);
}

void ui_quick_show(void)
{
    if (s_root) return;
    uint32_t bg, tick, hand;
    face_palette_classic(&bg, &tick, &hand);
    lv_color_t b = lv_color_hex(bg), t = lv_color_hex(tick);
    s_saved = screen_power_brightness();

    /* A see-through backdrop: a tap outside the panel closes it. */
    s_root = lv_obj_create(lv_screen_active());
    lv_obj_remove_style_all(s_root);
    lv_obj_set_size(s_root, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(s_root, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_root, LV_OPA_40, 0);
    lv_obj_add_flag(s_root, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(s_root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(s_root, backdrop_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *panel = lv_obj_create(s_root);
    lv_obj_remove_style_all(panel);
    lv_obj_set_size(panel, LV_PCT(92), PANEL_H);
    lv_obj_align(panel, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(panel, lv_color_mix(t, b, 60), 0);
    lv_obj_set_style_radius(panel, 32, 0);
    lv_obj_set_style_pad_hor(panel, 26, 0);
    lv_obj_set_style_pad_top(panel, 26, 0);
    lv_obj_set_style_pad_row(panel, 22, 0);
    lv_obj_set_flex_flow(panel, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(panel, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_add_flag(panel, LV_OBJ_FLAG_CLICKABLE);   /* taps on it don't close */
    lv_obj_remove_flag(panel, LV_OBJ_FLAG_SCROLLABLE);

    s_value = lv_label_create(panel);
    lv_obj_set_style_text_font(s_value, &watch_font_24, 0);
    lv_obj_set_style_text_color(s_value, lv_color_hex(hand), 0);
    set_value_text();

    lv_obj_t *slider = lv_slider_create(panel);
    lv_obj_set_size(slider, LV_PCT(100), 36);
    lv_slider_set_range(slider, MIN_PERCENT, 100);
    lv_slider_set_value(slider, screen_power_brightness(), LV_ANIM_OFF);
    lv_obj_set_style_bg_color(slider, lv_color_mix(t, b, 30), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(slider, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(slider, t, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(slider, lv_color_hex(hand), LV_PART_KNOB);
    lv_obj_set_style_pad_all(slider, 8, LV_PART_KNOB);
    lv_obj_set_ext_click_area(slider, 24);
    lv_obj_add_event_cb(slider, slider_cb, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(slider, slider_cb, LV_EVENT_RELEASED, NULL);

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, panel);
    lv_anim_set_values(&a, -PANEL_H, 0);
    lv_anim_set_duration(&a, 180);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&a, slide_y);
    lv_anim_start(&a);

    s_timer = lv_timer_create(idle_cb, 250, NULL);
}
