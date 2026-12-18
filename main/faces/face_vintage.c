/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * Vintage analog faces, pre-rendered by tools/gen_vintage.py:
 *   diver    dive watch, one dial per palette; date with a cyclops,
 *            lollipop seconds hand.
 *   pilot    observer's watch, black with large numerals.
 *   bauhaus  plain cream dial; hands drawn as lines at runtime.
 * Bitmap hands move like the textured faces' (minute hand in 30 s steps).
 */

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "face.h"
#include "faces_assets.h"
#include "vintage_assets.h"
#include "watch_fonts.h"

#include "assets.h"
#include "calendar.h"
#include "settings.h"

#define CX (FACE_DIAL_W / 2)
#define CY (FACE_DIAL_H / 2)

typedef struct {
    const char *id;
    uint32_t sec, lume;
} diver_colours_t;

static const diver_colours_t s_diver[] = { DIVER_COLOURS };

static lv_image_dsc_t s_dial_dsc, s_hour_dsc, s_min_dsc;
static lv_obj_t *s_hour, *s_min, *s_sec, *s_sec_dot, *s_date;
static lv_obj_t *s_line_hour, *s_line_min;
static lv_point_precise_t s_sec_pts[2], s_hour_pts[2], s_min_pts[2];
static int s_sec_len, s_sec_tail, s_dot_r;
static int s_last_min_step, s_last_hour_step, s_last_mday;

static const uint8_t *asset(const char *fmt, const char *a)
{
    char name[32];
    snprintf(name, sizeof(name), fmt, a);
    return assets_get(name, NULL);
}

static const char *palette(void)
{
    const char *p = settings_palette();
    for (size_t i = 0; i < sizeof(s_diver) / sizeof(s_diver[0]); i++) {
        if (strcmp(p, s_diver[i].id) == 0) return p;
    }
    return s_diver[0].id;
}

static const diver_colours_t *diver_colours(void)
{
    const char *p = palette();
    for (size_t i = 0; i < sizeof(s_diver) / sizeof(s_diver[0]); i++) {
        if (strcmp(p, s_diver[i].id) == 0) return &s_diver[i];
    }
    return &s_diver[0];
}

static void init_dsc(lv_image_dsc_t *d, const uint8_t *data, int w, int h, lv_color_format_t cf, int bpp)
{
    memset(d, 0, sizeof(*d));
    d->header.magic = LV_IMAGE_HEADER_MAGIC;
    d->header.cf = cf;
    d->header.w = w;
    d->header.h = h;
    d->header.stride = w * bpp;
    d->data_size = (uint32_t)(w * h * bpp);
    d->data = data;
}

static void reset(void)
{
    s_hour = s_min = s_sec = s_sec_dot = s_date = s_line_hour = s_line_min = NULL;
    s_last_min_step = s_last_hour_step = s_last_mday = -1;
    s_dot_r = 0;
}

static lv_obj_t *dial(lv_obj_t *root, const uint8_t *data)
{
    init_dsc(&s_dial_dsc, data, FACE_DIAL_W, FACE_DIAL_H, LV_COLOR_FORMAT_RGB565, 2);
    lv_obj_t *img = lv_image_create(root);
    lv_image_set_src(img, &s_dial_dsc);
    lv_obj_set_pos(img, 0, 0);
    lv_obj_remove_flag(img, LV_OBJ_FLAG_CLICKABLE);
    return img;
}

static lv_obj_t *image_hand(lv_obj_t *root, lv_image_dsc_t *dsc, const uint8_t *data, int w, int h, int px, int py)
{
    init_dsc(dsc, data, w, h, LV_COLOR_FORMAT_ARGB8888, 4);
    lv_obj_t *img = lv_image_create(root);
    lv_image_set_src(img, dsc);
    lv_image_set_pivot(img, px, py);
    lv_image_set_antialias(img, true);
    lv_obj_set_pos(img, CX - px, CY - py);
    lv_obj_remove_flag(img, LV_OBJ_FLAG_CLICKABLE);
    return img;
}

static lv_obj_t *line(lv_obj_t *root, int width, uint32_t color, bool rounded)
{
    lv_obj_t *l = lv_line_create(root);
    lv_obj_set_style_line_width(l, width, 0);
    lv_obj_set_style_line_color(l, lv_color_hex(color), 0);
    lv_obj_set_style_line_rounded(l, rounded, 0);
    lv_obj_remove_flag(l, LV_OBJ_FLAG_CLICKABLE);
    return l;
}

static lv_obj_t *dot(lv_obj_t *root, int cx, int cy, int d, uint32_t fill, uint32_t border)
{
    lv_obj_t *o = lv_obj_create(root);
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, d, d);
    lv_obj_set_pos(o, cx - d / 2, cy - d / 2);
    lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(o, lv_color_hex(fill), 0);
    if (border) {
        lv_obj_set_style_border_width(o, 2, 0);
        lv_obj_set_style_border_color(o, lv_color_hex(border), 0);
    }
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
    return o;
}

static void polar(lv_point_precise_t *p, float deg, float r)
{
    float a = (deg - 90.0f) * (float)M_PI / 180.0f;
    p->x = CX + cosf(a) * r;
    p->y = CY + sinf(a) * r;
}

static void date_click_cb(lv_event_t *e)
{
    (void)e;
    calendar_open();
}

static void update(const struct tm *t)
{
    float sdeg = t->tm_sec * 6.0f;
    polar(&s_sec_pts[0], sdeg + 180.0f, s_sec_tail);
    polar(&s_sec_pts[1], sdeg, s_sec_len);
    lv_line_set_points(s_sec, s_sec_pts, 2);
    if (s_sec_dot) {
        lv_point_precise_t c;
        polar(&c, sdeg, s_sec_len - 34);
        lv_obj_set_pos(s_sec_dot, (int)c.x - s_dot_r, (int)c.y - s_dot_r);
    }

    int min_step = t->tm_min * 2 + t->tm_sec / 30;
    int hour_step = (t->tm_hour % 12) * 60 + t->tm_min;
    if (min_step != s_last_min_step) {
        s_last_min_step = min_step;
        if (s_min) lv_image_set_rotation(s_min, min_step * 30);
        if (s_line_min) {
            polar(&s_min_pts[0], min_step * 3.0f + 180.0f, 22);
            polar(&s_min_pts[1], min_step * 3.0f, 168);
            lv_line_set_points(s_line_min, s_min_pts, 2);
        }
    }
    if (hour_step != s_last_hour_step) {
        s_last_hour_step = hour_step;
        if (s_hour) lv_image_set_rotation(s_hour, hour_step * 5);
        if (s_line_hour) {
            polar(&s_hour_pts[0], hour_step * 0.5f + 180.0f, 16);
            polar(&s_hour_pts[1], hour_step * 0.5f, 104);
            lv_line_set_points(s_line_hour, s_hour_pts, 2);
        }
    }
    if (s_date && t->tm_mday != s_last_mday) {
        s_last_mday = t->tm_mday;
        lv_label_set_text_fmt(s_date, "%d", t->tm_mday);
    }
}

/* ---- diver ---- */

static bool diver_available(void)
{
    const char *p = palette();
    return asset("diver_%s_dial", p) && asset("diver_%s_hour", p) && asset("diver_%s_min", p);
}

static void diver_create(lv_obj_t *root)
{
    reset();
    const char *p = palette();
    const diver_colours_t *c = diver_colours();
    lv_obj_t *d = dial(root, asset("diver_%s_dial", p));
    if (face_palette_custom(NULL)) face_tint(d, LV_OPA_50);   /* silver dial, tinted */

    /* Under the cyclops the date looks larger than the window. */
    s_date = lv_label_create(root);
    lv_obj_set_style_text_font(s_date, &watch_font_32, 0);
    lv_obj_set_style_text_color(s_date, lv_color_hex(0x101010), 0);
    lv_obj_set_style_text_align(s_date, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(s_date, DIVER_DATE_W + 4);
    lv_label_set_text(s_date, "");
    lv_obj_set_pos(s_date, DIVER_DATE_CX - (DIVER_DATE_W + 4) / 2, DIVER_DATE_CY - 18);
    lv_obj_add_flag(s_date, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(s_date, 16);
    lv_obj_add_event_cb(s_date, date_click_cb, LV_EVENT_CLICKED, NULL);

    s_hour = image_hand(root, &s_hour_dsc, asset("diver_%s_hour", p), DIVER_HOUR_W, DIVER_HOUR_H,
                        DIVER_HOUR_PX, DIVER_HOUR_PY);
    s_min = image_hand(root, &s_min_dsc, asset("diver_%s_min", p), DIVER_MIN_W, DIVER_MIN_H,
                       DIVER_MIN_PX, DIVER_MIN_PY);
    face_tint_marks(s_hour);
    face_tint_marks(s_min);
    s_sec = line(root, 3, face_marks_color(c->sec), true);
    s_sec_len = 160;
    s_sec_tail = 30;
    s_dot_r = 8;
    s_sec_dot = dot(root, CX, CY, 2 * s_dot_r, c->lume, c->sec);
    dot(root, CX, CY, 14, c->sec, 0);
}

/* ---- pilot ---- */

static bool pilot_available(void)
{
    return assets_get("pilot_dial", NULL) && assets_get("pilot_hour", NULL) && assets_get("pilot_min", NULL);
}

static void pilot_create(lv_obj_t *root)
{
    reset();
    face_tint(dial(root, assets_get("pilot_dial", NULL)), LV_OPA_40);
    /* The numerals and text are white on a black dial: multiplied by the
     * hand colour, they take it and the black stays black (as if the white
     * were transparent over a layer of the colour, without another bitmap). */
    uint32_t hands;
    if (face_hand_color(&hands)) {
        lv_obj_t *m = lv_obj_create(root);
        lv_obj_remove_style_all(m);
        lv_obj_set_size(m, FACE_DIAL_W, FACE_DIAL_H);
        lv_obj_set_style_bg_color(m, lv_color_hex(hands), 0);
        lv_obj_set_style_bg_opa(m, LV_OPA_COVER, 0);
        lv_obj_set_style_blend_mode(m, LV_BLEND_MODE_MULTIPLY, 0);
        lv_obj_remove_flag(m, LV_OBJ_FLAG_CLICKABLE);
    }
    s_hour = image_hand(root, &s_hour_dsc, assets_get("pilot_hour", NULL), PILOT_HOUR_W, PILOT_HOUR_H,
                        PILOT_HOUR_PX, PILOT_HOUR_PY);
    s_min = image_hand(root, &s_min_dsc, assets_get("pilot_min", NULL), PILOT_MIN_W, PILOT_MIN_H,
                       PILOT_MIN_PX, PILOT_MIN_PY);
    face_tint_marks(s_hour);
    face_tint_marks(s_min);
    s_sec = line(root, 2, face_marks_color(0xE8E8E0), true);
    s_sec_len = 186;
    s_sec_tail = 34;
    dot(root, CX, CY, 12, 0x2C468C, 0);
}

/* ---- bauhaus ---- */

static bool bauhaus_available(void)
{
    return assets_get("bauhaus_dial", NULL) != NULL;
}

static void bauhaus_create(lv_obj_t *root)
{
    reset();
    face_tint(dial(root, assets_get("bauhaus_dial", NULL)), LV_OPA_40);
    /* Dark hands on the cream dial, or the hand colour. */
    uint32_t hand = face_marks_color(0x26262A);
    s_line_hour = line(root, 7, hand, false);
    s_line_min = line(root, 5, hand, false);
    s_sec = line(root, 2, 0xC4262E, false);
    s_sec_len = 176;
    s_sec_tail = 36;
    dot(root, CX, CY, 12, 0x26262A, 0);
    dot(root, CX, CY, 6, 0xC4262E, 0);
}

static void destroy(void)
{
    reset();
}

const face_def_t face_diver = {
    .id = "diver",
    .name = S_FACE_DIVER,
    .available = diver_available,
    .create = diver_create,
    .update = update,
    .destroy = destroy,
};

const face_def_t face_pilot = {
    .id = "pilot",
    .name = S_FACE_PILOT,
    .available = pilot_available,
    .create = pilot_create,
    .update = update,
    .destroy = destroy,
};

const face_def_t face_bauhaus = {
    .id = "bauhaus",
    .name = S_FACE_BAUHAUS,
    .available = bauhaus_available,
    .create = bauhaus_create,
    .update = update,
    .destroy = destroy,
};
