/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * "classic": minimal dark face in the colours of the chosen palette.
 * lv_scale draws the ticks, three lv_line objects are the hands. No
 * bitmaps, very cheap to draw.
 */

#include <math.h>

#include "face.h"
#include "watch_fonts.h"

#define FACE_SIZE   380
#define CENTER      (FACE_SIZE / 2)

static lv_obj_t *s_hand_hour, *s_hand_min, *s_hand_sec;
static lv_point_precise_t s_pts_hour[2], s_pts_min[2], s_pts_sec[2];

/* Hand from the center outward; angle 0 = 12 o'clock, clockwise. */
static void set_hand(lv_obj_t *line, lv_point_precise_t *pts, float angle_deg, int length)
{
    float rad = (angle_deg - 90.0f) * (float)M_PI / 180.0f;
    pts[0].x = CENTER;
    pts[0].y = CENTER;
    pts[1].x = CENTER + (int)(cosf(rad) * length);
    pts[1].y = CENTER + (int)(sinf(rad) * length);
    lv_line_set_points(line, pts, 2);
}

static lv_obj_t *make_hand(lv_obj_t *parent, int width, uint32_t color)
{
    lv_obj_t *line = lv_line_create(parent);
    lv_obj_set_style_line_width(line, width, 0);
    lv_obj_set_style_line_color(line, lv_color_hex(color), 0);
    lv_obj_set_style_line_rounded(line, true, 0);
    lv_obj_remove_flag(line, LV_OBJ_FLAG_CLICKABLE);
    return line;
}

static void create(lv_obj_t *root)
{
    uint32_t bg, tick, hand;
    face_palette_classic(&bg, &tick, &hand);
    lv_obj_set_style_bg_color(root, lv_color_hex(bg), 0);

    /* Scale and hands share a centered container so the hands pivot on
     * the dial's center. */
    lv_obj_t *face = lv_obj_create(root);
    lv_obj_remove_style_all(face);
    lv_obj_set_size(face, FACE_SIZE, FACE_SIZE);
    lv_obj_center(face);
    lv_obj_remove_flag(face, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *scale = lv_scale_create(face);
    lv_obj_set_size(scale, FACE_SIZE, FACE_SIZE);
    lv_obj_set_pos(scale, 0, 0);
    lv_obj_remove_flag(scale, LV_OBJ_FLAG_CLICKABLE);
    lv_scale_set_mode(scale, LV_SCALE_MODE_ROUND_OUTER);
    lv_scale_set_total_tick_count(scale, 60);
    lv_scale_set_major_tick_every(scale, 5);
    lv_scale_set_label_show(scale, false);
    lv_scale_set_range(scale, 0, 59);
    lv_scale_set_angle_range(scale, 360);
    lv_scale_set_rotation(scale, 270);
    lv_obj_set_style_line_color(scale, lv_color_hex(tick), LV_PART_ITEMS);
    lv_obj_set_style_line_color(scale, lv_color_hex(hand), LV_PART_INDICATOR);

    lv_obj_t *brand = lv_label_create(face);
    lv_label_set_text(brand, "OpenESPWatch");
    lv_obj_set_style_text_font(brand, &watch_font_20, 0);
    lv_obj_set_style_text_color(brand, lv_color_hex(tick), 0);
    lv_obj_align(brand, LV_ALIGN_CENTER, 0, -84);
    lv_obj_remove_flag(brand, LV_OBJ_FLAG_CLICKABLE);

    s_hand_hour = make_hand(face, 10, hand);
    s_hand_min  = make_hand(face, 6,  hand);
    s_hand_sec  = make_hand(face, 2,  0xFF3030);
}

static void update(const struct tm *t)
{
    set_hand(s_hand_hour, s_pts_hour, (t->tm_hour % 12) * 30.0f + t->tm_min * 0.5f, CENTER * 52 / 100);
    set_hand(s_hand_min,  s_pts_min,  t->tm_min * 6.0f + t->tm_sec * 0.1f,          CENTER * 74 / 100);
    set_hand(s_hand_sec,  s_pts_sec,  t->tm_sec * 6.0f,                              CENTER * 82 / 100);
}

static void destroy(void)
{
    s_hand_hour = s_hand_min = s_hand_sec = NULL;
}

const face_def_t face_classic = {
    .id = "classic",
    .name = S_FACE_CLASSIC,
    .create = create,
    .update = update,
    .destroy = destroy,
};
