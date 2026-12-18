/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * Dial colour chooser (ui_color.h). The free colours are a grid: twelve
 * hues in three shades, and a row of greys, picked with one tap.
 */

#include "ui_color.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "lvgl.h"

#include "faces/face.h"
#include "i18n.h"
#include "settings.h"
#include "ui_chooser.h"
#include "watch_fonts.h"

#define COLS     6
#define SWATCH   52
#define GAP      8

static lv_obj_t *s_grid_popup;
static bool s_hands;     /* choosing the hand colour, not the dial's */

static void set_color(const char *id)
{
    if (s_hands) settings_set_hand_color(id);
    else settings_set_palette(id);
}

/* Hands: "Standard" first. Then the palettes, then "Custom colour…". */
static int first(void) { return s_hands ? 1 : 0; }

static const char *palette_label(int i)
{
    if (s_hands && i == 0) return tr(S_COLOR_STANDARD);
    i -= first();
    if (i < face_palette_count()) return face_palette_name(i);
    return tr(S_PAL_CUSTOM);
}
static void close_grid(void)
{
    if (s_grid_popup) {
        lv_obj_delete_async(s_grid_popup);
        s_grid_popup = NULL;
    }
}

static void swatch_cb(lv_event_t *e)
{
    uint32_t rgb = (uint32_t)(uintptr_t)lv_event_get_user_data(e);
    char id[8];
    snprintf(id, sizeof(id), "#%06lX", (unsigned long)rgb);
    set_color(id);
    close_grid();
}

static void backdrop_cb(lv_event_t *e)
{
    if (lv_event_get_target(e) == lv_event_get_current_target(e)) close_grid();
}

static void swatch(lv_obj_t *grid, uint32_t rgb, uint32_t current)
{
    lv_obj_t *b = lv_obj_create(grid);
    lv_obj_remove_style_all(b);
    lv_obj_set_size(b, SWATCH, SWATCH);
    lv_obj_set_style_radius(b, 10, 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(rgb), 0);
    if (rgb == current) {
        lv_obj_set_style_border_width(b, 4, 0);
        lv_obj_set_style_border_color(b, lv_color_white(), 0);
    }
    lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(b, swatch_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)rgb);
}

static void show_grid(void)
{
    uint32_t current = 0xFFFFFFFF;
    if (s_hands) {
        const char *h = settings_hand_color();
        if (h[0] == '#') current = (uint32_t)strtoul(h + 1, NULL, 16);
    } else {
        face_palette_custom(&current);
    }

    s_grid_popup = lv_obj_create(lv_screen_active());
    lv_obj_remove_style_all(s_grid_popup);
    lv_obj_set_size(s_grid_popup, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(s_grid_popup, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_grid_popup, LV_OPA_90, 0);
    lv_obj_add_flag(s_grid_popup, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_grid_popup, backdrop_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *title = lv_label_create(s_grid_popup);
    lv_obj_set_style_text_font(title, &watch_font_24, 0);
    lv_obj_set_style_text_color(title, lv_color_white(), 0);
    lv_label_set_text(title, tr(S_DIAL_COLOR));
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 40);

    lv_obj_t *grid = lv_obj_create(s_grid_popup);
    lv_obj_remove_style_all(grid);
    lv_obj_set_size(grid, COLS * SWATCH + (COLS - 1) * GAP, LV_SIZE_CONTENT);
    lv_obj_align(grid, LV_ALIGN_CENTER, 0, 16);
    lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_row(grid, GAP, 0);
    lv_obj_set_style_pad_column(grid, GAP, 0);
    lv_obj_remove_flag(grid, LV_OBJ_FLAG_SCROLLABLE);

    /* Twelve hues in rows of six: vivid, light and dark of each. */
    static const uint8_t shades[3][2] = { { 85, 95 }, { 40, 100 }, { 90, 55 } };   /* S, V */
    for (int half = 0; half < 2; half++) {
        for (int sh = 0; sh < 3; sh++) {
            for (int i = 0; i < COLS; i++) {
                int hue = (half * COLS + i) * 30;
                lv_color_t c = lv_color_hsv_to_rgb(hue, shades[sh][0], shades[sh][1]);
                swatch(grid, lv_color_to_u32(c) & 0xFFFFFF, current);
            }
        }
    }
    static const uint32_t greys[COLS] = { 0xF2F2F2, 0xBDBDBD, 0x8A8A8A, 0x5C5C5C, 0x333333, 0x1A1A1A };
    for (int i = 0; i < COLS; i++) swatch(grid, greys[i], current);
}

static void pick(int i)
{
    if (s_hands && i == 0) {
        set_color("");
        return;
    }
    i -= first();
    if (i < face_palette_count()) set_color(face_palette_id(i));
    else show_grid();
}

static void show(bool hands)
{
    s_hands = hands;
    const char *id = hands ? settings_hand_color() : settings_palette();
    int cur;
    if (hands && !id[0]) cur = 0;
    else if (id[0] == '#') cur = first() + face_palette_count();
    else cur = first() + face_palette_find(id);
    ui_chooser_show(tr(hands ? S_COLOR_HANDS : S_COLOR_DIAL), first() + face_palette_count() + 1,
                    palette_label, NULL, cur, pick);
}

static char s_what[2][64];

static const char *what_label(int i)
{
    return s_what[i];
}

static void what_pick(int i)
{
    show(i == 1);
}

void ui_color_choose(void)
{
    snprintf(s_what[0], sizeof(s_what[0]), "%s: %s", tr(S_COLOR_DIAL), face_color_name(settings_palette()));
    snprintf(s_what[1], sizeof(s_what[1]), "%s: %s", tr(S_COLOR_HANDS), face_color_name(settings_hand_color()));
    ui_chooser_show(tr(S_DIAL_COLOR), 2, what_label, NULL, -1, what_pick);
}
