/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * "guilloche" and "rose": textured dial with applied baton indices,
 * dauphine hands, small seconds at 6 and a date window at 3. The two share
 * the layout and differ in colour: pale silver and warm rose gold.
 *
 * The dial and hands are pre-rendered by tools/gen_faces.py and read from
 * the storage partition (assets.c); only the hands, the small-seconds hand
 * and the date are drawn at runtime. The minute hand moves in 30 s steps
 * and the hour hand per minute, which keeps the large rotated redraws rare.
 */

#include <math.h>
#include <stdio.h>

#include "face.h"
#include "guilloche_assets.h"
#include "watch_fonts.h"

#include "assets.h"
#include "calendar.h"

#define CX (GUILLOCHE_DIAL_W / 2)
#define CY (GUILLOCHE_DIAL_H / 2)
#define SUB_HAND_LEN (GUILLOCHE_SUB_R - 12)

typedef struct {
    const char *dial, *hour, *min;   /* asset names */
    uint32_t date, sec, cap, cap_border, pin;
} style_t;

static const style_t s_silver = {
    "guilloche_dial", "guilloche_hour", "guilloche_min",
    .date = 0x4A4A58, .sec = 0x2E2E3A, .cap = 0xD8D9E2, .cap_border = 0x60606E, .pin = 0x2E2E3A,
};

static const style_t s_rose = {
    "rose_dial", "rose_hour", "rose_min",
    .date = 0x5C3628, .sec = 0x50301E, .cap = 0xECC4AC, .cap_border = 0x6E402E, .pin = 0x3C2218,
};

static lv_image_dsc_t s_dial_dsc, s_hour_dsc, s_min_dsc;
static lv_obj_t *s_hour, *s_min, *s_sec, *s_date;
static lv_point_precise_t s_sec_pts[2];
static int s_last_min_step = -1, s_last_hour_step = -1, s_last_mday = -1;

static void init_dsc(lv_image_dsc_t *d, const uint8_t *data, int w, int h, lv_color_format_t cf, int bpp)
{
    d->header.magic = LV_IMAGE_HEADER_MAGIC;
    d->header.cf = cf;
    d->header.flags = 0;
    d->header.w = w;
    d->header.h = h;
    d->header.stride = w * bpp;
    d->data_size = (uint32_t)(w * h * bpp);
    d->data = data;
}

static lv_obj_t *make_hand(lv_obj_t *root, const lv_image_dsc_t *dsc, int px, int py)
{
    lv_obj_t *img = lv_image_create(root);
    lv_image_set_src(img, dsc);
    lv_image_set_pivot(img, px, py);
    lv_image_set_antialias(img, true);
    lv_obj_set_pos(img, CX - px, CY - py);
    lv_obj_remove_flag(img, LV_OBJ_FLAG_CLICKABLE);
    return img;
}

static lv_obj_t *make_dot(lv_obj_t *root, int cx, int cy, int d, uint32_t fill, uint32_t border)
{
    lv_obj_t *o = lv_obj_create(root);
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, d, d);
    lv_obj_set_pos(o, cx - d / 2, cy - d / 2);
    lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(o, lv_color_hex(fill), 0);
    if (border) {
        lv_obj_set_style_border_width(o, 1, 0);
        lv_obj_set_style_border_color(o, lv_color_hex(border), 0);
    }
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
    return o;
}

static bool available(const style_t *st)
{
    return assets_get(st->dial, NULL) && assets_get(st->hour, NULL) && assets_get(st->min, NULL);
}

static void date_click_cb(lv_event_t *e)
{
    (void)e;
    calendar_open();
}

static void create(lv_obj_t *root, const style_t *st)
{
    const uint8_t *dial_start = assets_get(st->dial, NULL);
    const uint8_t *hour_start = assets_get(st->hour, NULL);
    const uint8_t *min_start = assets_get(st->min, NULL);
    init_dsc(&s_dial_dsc, dial_start, GUILLOCHE_DIAL_W, GUILLOCHE_DIAL_H, LV_COLOR_FORMAT_RGB565, 2);
    init_dsc(&s_hour_dsc, hour_start, GUILLOCHE_HOUR_W, GUILLOCHE_HOUR_H, LV_COLOR_FORMAT_ARGB8888, 4);
    init_dsc(&s_min_dsc,  min_start,  GUILLOCHE_MIN_W,  GUILLOCHE_MIN_H,  LV_COLOR_FORMAT_ARGB8888, 4);

    lv_obj_t *dial = lv_image_create(root);
    lv_image_set_src(dial, &s_dial_dsc);
    lv_obj_set_pos(dial, 0, 0);
    lv_obj_remove_flag(dial, LV_OBJ_FLAG_CLICKABLE);

    s_date = lv_label_create(root);
    lv_obj_set_style_text_font(s_date, &watch_font_24, 0);
    lv_obj_set_style_text_color(s_date, lv_color_hex(st->date), 0);
    lv_obj_set_style_text_align(s_date, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(s_date, 44);
    lv_label_set_text(s_date, "");
    lv_obj_set_pos(s_date, GUILLOCHE_DATE_CX - 22, GUILLOCHE_DATE_CY - 13);
    /* Tap the date for the calendar. */
    lv_obj_add_flag(s_date, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(s_date, 18);
    lv_obj_add_event_cb(s_date, date_click_cb, LV_EVENT_CLICKED, NULL);

    /* Small seconds hand with a short counterweight tail. */
    s_sec = lv_line_create(root);
    lv_obj_set_style_line_width(s_sec, 2, 0);
    lv_obj_set_style_line_color(s_sec, lv_color_hex(st->sec), 0);
    lv_obj_set_style_line_rounded(s_sec, true, 0);
    lv_obj_remove_flag(s_sec, LV_OBJ_FLAG_CLICKABLE);
    make_dot(root, GUILLOCHE_SUB_CX, GUILLOCHE_SUB_CY, 7, st->sec, 0);

    s_hour = make_hand(root, &s_hour_dsc, GUILLOCHE_HOUR_PIVOT_X, GUILLOCHE_HOUR_PIVOT_Y);
    s_min  = make_hand(root, &s_min_dsc,  GUILLOCHE_MIN_PIVOT_X,  GUILLOCHE_MIN_PIVOT_Y);

    make_dot(root, CX, CY, 16, st->cap, st->cap_border);
    make_dot(root, CX, CY, 5, st->pin, 0);

    s_last_min_step = s_last_hour_step = s_last_mday = -1;
}

static void update(const struct tm *t)
{
    float rad = (t->tm_sec * 6.0f - 90.0f) * (float)M_PI / 180.0f;
    float c = cosf(rad), s = sinf(rad);
    s_sec_pts[0].x = GUILLOCHE_SUB_CX - c * 10;
    s_sec_pts[0].y = GUILLOCHE_SUB_CY - s * 10;
    s_sec_pts[1].x = GUILLOCHE_SUB_CX + c * SUB_HAND_LEN;
    s_sec_pts[1].y = GUILLOCHE_SUB_CY + s * SUB_HAND_LEN;
    lv_line_set_points(s_sec, s_sec_pts, 2);

    int min_step = t->tm_min * 2 + t->tm_sec / 30;
    if (min_step != s_last_min_step) {
        s_last_min_step = min_step;
        lv_image_set_rotation(s_min, min_step * 30);  /* 3.0° per step, in 0.1° */
    }
    int hour_step = (t->tm_hour % 12) * 60 + t->tm_min;
    if (hour_step != s_last_hour_step) {
        s_last_hour_step = hour_step;
        lv_image_set_rotation(s_hour, hour_step * 5);  /* 0.5° per minute */
    }
    if (t->tm_mday != s_last_mday) {
        s_last_mday = t->tm_mday;
        lv_label_set_text_fmt(s_date, "%d", t->tm_mday);
    }
}

static void destroy(void)
{
    s_hour = s_min = s_sec = s_date = NULL;
}

static bool silver_available(void) { return available(&s_silver); }
static void silver_create(lv_obj_t *root) { create(root, &s_silver); }
static bool rose_available(void) { return available(&s_rose); }
static void rose_create(lv_obj_t *root) { create(root, &s_rose); }

const face_def_t face_guilloche = {
    .id = "guilloche",
    .name = S_FACE_GUILLOCHE,
    .available = silver_available,
    .create = silver_create,
    .update = update,
    .destroy = destroy,
};

const face_def_t face_rose = {
    .id = "rose",
    .name = S_FACE_ROSE,
    .available = rose_available,
    .create = rose_create,
    .update = update,
    .destroy = destroy,
};
