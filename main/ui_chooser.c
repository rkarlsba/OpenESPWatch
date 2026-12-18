/* SPDX-License-Identifier: AGPL-3.0-or-later */
#include "ui_chooser.h"

#include <stdint.h>
#include <stdio.h>

#include "watch_fonts.h"

static lv_obj_t *s_popup = NULL;
static void (*s_on_pick)(int idx);
static void (*s_on_hold)(int idx);

void ui_chooser_close(void)
{
    if (s_popup) {
        lv_obj_delete_async(s_popup);
        s_popup = NULL;
    }
}

bool ui_chooser_is_open(void)
{
    return s_popup != NULL;
}

static void pick_cb(lv_event_t *e)
{
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    void (*fn)(int) = s_on_pick;
    ui_chooser_close();
    if (fn) {
        fn(idx);
    }
}

static void hold_cb(lv_event_t *e)
{
    void (*fn)(int) = s_on_hold;
    if (!fn) return;
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    /* No click when the finger lifts: the hold was the choice. */
    lv_indev_wait_release(lv_indev_active());
    ui_chooser_close();
    fn(idx);
}

void ui_chooser_on_hold(void (*on_hold)(int idx))
{
    s_on_hold = on_hold;
}

static void backdrop_cb(lv_event_t *e)
{
    /* Only taps on the dimmed area around the list close the chooser. */
    if (lv_event_get_target(e) == lv_event_get_current_target(e)) {
        ui_chooser_close();
    }
}

void ui_chooser_show(const char *title, int count, const char *(*label)(int),
                     const void *(*icon)(int), int current, void (*on_pick)(int idx))
{
    if (s_popup) {
        return;
    }
    s_on_pick = on_pick;
    s_on_hold = NULL;
    s_popup = lv_obj_create(lv_screen_active());
    lv_obj_remove_style_all(s_popup);
    lv_obj_set_size(s_popup, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(s_popup, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_popup, LV_OPA_80, 0);
    lv_obj_add_flag(s_popup, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_popup, backdrop_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *box = lv_obj_create(s_popup);
    /* Grow with the number of options, up to almost the full screen. */
    int h = 90 + count * 64;
    lv_obj_set_size(box, 350, h > 470 ? 470 : h);
    lv_obj_center(box);
    lv_obj_set_style_bg_color(box, lv_color_hex(0x16161C), 0);
    lv_obj_set_style_border_color(box, lv_color_hex(0x404048), 0);
    lv_obj_set_style_pad_all(box, 12, 0);
    lv_obj_set_style_pad_row(box, 8, 0);
    lv_obj_set_style_text_font(box, &watch_font_24, 0);
    lv_obj_set_style_text_color(box, lv_color_white(), 0);
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
    lv_obj_remove_flag(box, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *t = lv_label_create(box);
    lv_label_set_text(t, title);

    lv_obj_t *list = lv_list_create(box);
    lv_obj_set_width(list, LV_PCT(100));
    lv_obj_set_flex_grow(list, 1);
    lv_obj_set_style_bg_opa(list, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(list, 0, 0);
    lv_obj_t *cur_btn = NULL;
    for (int i = 0; i < count; i++) {
        char text[136];
        snprintf(text, sizeof(text), "%s%s", label(i), i == current ? "  " LV_SYMBOL_OK : "");
        lv_obj_t *btn = lv_list_add_button(list, icon ? icon(i) : NULL, text);
        lv_obj_set_style_pad_column(btn, 14, 0);
        lv_obj_set_height(btn, 56);
        lv_obj_set_style_bg_color(btn, lv_color_hex(i == current ? 0x2C2C3A : 0x1C1C22), 0);
        lv_obj_set_style_text_color(btn, lv_color_white(), 0);
        lv_obj_add_event_cb(btn, pick_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        lv_obj_add_event_cb(btn, hold_cb, LV_EVENT_LONG_PRESSED, (void *)(intptr_t)i);
        if (i == current) {
            cur_btn = btn;
        }
    }
    /* Long lists (languages) open scrolled to the current choice. */
    if (cur_btn) {
        lv_obj_update_layout(s_popup);
        lv_obj_scroll_to_view(cur_btn, LV_ANIM_OFF);
    }
}
