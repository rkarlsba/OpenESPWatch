/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * Textured faces, "guilloche" (wavy rings) and "sunburst" (rays from the
 * center): applied baton indices, dauphine hands, small seconds at 6 and
 * a date window at 3, in the dial colour chosen in settings (palette).
 *
 * Dials and hands are pre-rendered for every palette by tools/gen_faces.py
 * and read from the storage partition (assets.c); only the hands, the
 * small-seconds hand and the date are drawn at runtime. The minute hand
 * moves in 30 s steps and the hour hand per minute, which keeps the large
 * rotated redraws rare.
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "face.h"
#include "faces_assets.h"
#include "watch_fonts.h"

#include "assets.h"
#include "calendar.h"
#include "settings.h"

#define CX (FACE_DIAL_W / 2)
#define CY (FACE_DIAL_H / 2)
#define SUB_HAND_LEN (FACE_SUB_R - 12)

typedef struct {
    const char *id;
    i18n_str_t name;
    uint32_t date, sec, cap, cap_border, pin;   /* runtime colours */
    uint32_t cl_bg, cl_tick, cl_hand;           /* classic face */
} palette_t;

static const palette_t s_palettes[FACE_PALETTE_COUNT] = { FACE_PALETTES };

int face_palette_count(void) { return FACE_PALETTE_COUNT; }

const char *face_palette_id(int idx)
{
    return s_palettes[(idx >= 0 && idx < FACE_PALETTE_COUNT) ? idx : 0].id;
}

const char *face_palette_name(int idx)
{
    return tr(s_palettes[(idx >= 0 && idx < FACE_PALETTE_COUNT) ? idx : 0].name);
}

int face_palette_find(const char *id)
{
    for (int i = 0; id && i < FACE_PALETTE_COUNT; i++) {
        if (strcmp(id, s_palettes[i].id) == 0) {
            return i;
        }
    }
    return -1;
}

/* Representative colour of each palette, for faces that tint (silver:
 * none, the faces stay as drawn). Same order as FACE_PALETTES. */
static const uint32_t s_tints[FACE_PALETTE_COUNT] = { 0, 0xD98E73, 0xD9B878, 0x2F64C8, 0x2E8B57, 0x3A3D44 };

static bool parse_rgb(const char *id, uint32_t *rgb)
{
    if (!id || id[0] != '#' || strlen(id) != 7) return false;
    char *end;
    unsigned long v = strtoul(id + 1, &end, 16);
    if (*end) return false;
    if (rgb) *rgb = (uint32_t)v;
    return true;
}

bool face_palette_valid(const char *id)
{
    return parse_rgb(id, NULL) || face_palette_find(id) >= 0;
}

bool face_palette_custom(uint32_t *rgb)
{
    return parse_rgb(settings_palette(), rgb);
}

const char *face_palette_current_name(void)
{
    if (face_palette_custom(NULL)) return settings_palette();
    int i = face_palette_find(settings_palette());
    return face_palette_name(i < 0 ? 0 : i);
}

bool face_tint_color(uint32_t *rgb)
{
    if (face_palette_custom(rgb)) return true;
    int i = face_palette_find(settings_palette());
    if (i <= 0) return false;
    *rgb = s_tints[i];
    return true;
}

/* Hands in a palette colour: a hand-like shade of it (silver: silver). */
static const uint32_t s_hand_tints[FACE_PALETTE_COUNT] = { 0xD4D6DE, 0xE8A890, 0xE2C48A, 0x5B8DEF, 0x4CC27E, 0x5A5E66 };

bool face_hand_color(uint32_t *rgb)
{
    const char *id = settings_hand_color();
    if (!id[0]) return false;      /* "Standard": the face's own hands */
    if (parse_rgb(id, rgb)) return true;
    int i = face_palette_find(id);
    if (i < 0) return false;
    *rgb = s_hand_tints[i];
    return true;
}

bool face_marks(void)
{
    uint32_t c;
    return face_hand_color(&c);
}

uint32_t face_marks_color(uint32_t normal)
{
    uint32_t c;
    return face_hand_color(&c) ? c : normal;
}

void face_tint_marks(lv_obj_t *img)
{
    uint32_t c;
    if (!face_hand_color(&c)) return;
    lv_obj_set_style_image_recolor(img, lv_color_hex(c), 0);
    lv_obj_set_style_image_recolor_opa(img, LV_OPA_80, 0);
}

const char *face_color_name(const char *id)
{
    if (!id[0]) return tr(S_COLOR_STANDARD);
    if (parse_rgb(id, NULL)) return id;
    int i = face_palette_find(id);
    return face_palette_name(i < 0 ? 0 : i);
}

void face_tint(lv_obj_t *img, lv_opa_t opa)
{
    uint32_t c;
    if (!face_tint_color(&c)) return;
    lv_obj_set_style_image_recolor(img, lv_color_hex(c), 0);
    lv_obj_set_style_image_recolor_opa(img, opa, 0);
}

uint32_t face_mix(uint32_t a, uint32_t b, uint8_t t)
{
    uint32_t out = 0;
    for (int sh = 0; sh <= 16; sh += 8) {
        int x = (a >> sh) & 0xFF, y = (b >> sh) & 0xFF;
        out |= (uint32_t)((x * (255 - t) + y * t) / 255) << sh;
    }
    return out;
}

static const palette_t *cur_palette(void)
{
    int i = face_palette_find(settings_palette());
    return &s_palettes[i < 0 ? 0 : i];
}

void face_palette_classic(uint32_t *bg, uint32_t *tick, uint32_t *hand)
{
    uint32_t c;
    if (face_palette_custom(&c)) {
        *bg = face_mix(0x0A0A0C, c, 60);
        *tick = face_mix(c, 0xFFFFFF, 150);
        *hand = face_mix(c, 0xFFFFFF, 220);
    } else {
        const palette_t *p = cur_palette();
        *bg = p->cl_bg;
        *tick = p->cl_tick;
        *hand = p->cl_hand;
    }
    if (face_hand_color(&c)) {
        *tick = c;
        *hand = c;
    }
}

static const uint8_t *asset(const char *fmt, const char *a, const char *b)
{
    char name[32];
    snprintf(name, sizeof(name), fmt, a, b);
    return assets_get(name, NULL);
}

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

static bool available(const char *texture)
{
    const char *pal = cur_palette()->id;
    return asset("%s_%s_dial", texture, pal) && asset("hand_%s_%s", pal, "hour") &&
           asset("hand_%s_%s", pal, "min");
}

static void date_click_cb(lv_event_t *e)
{
    (void)e;
    calendar_open();
}

static void create(lv_obj_t *root, const char *texture)
{
    const palette_t *st = cur_palette();
    const uint8_t *dial_start = asset("%s_%s_dial", texture, st->id);
    const uint8_t *hour_start = asset("hand_%s_%s", st->id, "hour");
    const uint8_t *min_start = asset("hand_%s_%s", st->id, "min");
    init_dsc(&s_dial_dsc, dial_start, FACE_DIAL_W, FACE_DIAL_H, LV_COLOR_FORMAT_RGB565, 2);
    init_dsc(&s_hour_dsc, hour_start, FACE_HOUR_W, FACE_HOUR_H, LV_COLOR_FORMAT_ARGB8888, 4);
    init_dsc(&s_min_dsc,  min_start,  FACE_MIN_W,  FACE_MIN_H,  LV_COLOR_FORMAT_ARGB8888, 4);

    lv_obj_t *dial = lv_image_create(root);
    lv_image_set_src(dial, &s_dial_dsc);
    lv_obj_set_pos(dial, 0, 0);
    lv_obj_remove_flag(dial, LV_OBJ_FLAG_CLICKABLE);
    /* A free colour: the silver dial, tinted. */
    if (face_palette_custom(NULL)) face_tint(dial, LV_OPA_50);

    s_date = lv_label_create(root);
    lv_obj_set_style_text_font(s_date, &watch_font_24, 0);
    lv_obj_set_style_text_color(s_date, lv_color_hex(st->date), 0);
    lv_obj_set_style_text_align(s_date, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(s_date, 44);
    lv_label_set_text(s_date, "");
    lv_obj_set_pos(s_date, FACE_DATE_CX - 22, FACE_DATE_CY - 13);
    /* Tap the date for the calendar. */
    lv_obj_add_flag(s_date, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(s_date, 18);
    lv_obj_add_event_cb(s_date, date_click_cb, LV_EVENT_CLICKED, NULL);

    /* Small seconds hand with a short counterweight tail. */
    s_sec = lv_line_create(root);
    lv_obj_set_style_line_width(s_sec, 2, 0);
    lv_obj_set_style_line_color(s_sec, lv_color_hex(face_marks_color(st->sec)), 0);
    lv_obj_set_style_line_rounded(s_sec, true, 0);
    lv_obj_remove_flag(s_sec, LV_OBJ_FLAG_CLICKABLE);
    make_dot(root, FACE_SUB_CX, FACE_SUB_CY, 7, face_marks_color(st->sec), 0);

    s_hour = make_hand(root, &s_hour_dsc, FACE_HOUR_PIVOT_X, FACE_HOUR_PIVOT_Y);
    s_min  = make_hand(root, &s_min_dsc,  FACE_MIN_PIVOT_X,  FACE_MIN_PIVOT_Y);
    face_tint_marks(s_hour);
    face_tint_marks(s_min);

    make_dot(root, CX, CY, 16, st->cap, st->cap_border);
    make_dot(root, CX, CY, 5, st->pin, 0);

    s_last_min_step = s_last_hour_step = s_last_mday = -1;
}

static void update(const struct tm *t)
{
    float rad = (t->tm_sec * 6.0f - 90.0f) * (float)M_PI / 180.0f;
    float c = cosf(rad), s = sinf(rad);
    s_sec_pts[0].x = FACE_SUB_CX - c * 10;
    s_sec_pts[0].y = FACE_SUB_CY - s * 10;
    s_sec_pts[1].x = FACE_SUB_CX + c * SUB_HAND_LEN;
    s_sec_pts[1].y = FACE_SUB_CY + s * SUB_HAND_LEN;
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

static bool guilloche_available(void) { return available("guilloche"); }
static void guilloche_create(lv_obj_t *root) { create(root, "guilloche"); }
static bool sunburst_available(void) { return available("sunburst"); }
static void sunburst_create(lv_obj_t *root) { create(root, "sunburst"); }

const face_def_t face_guilloche = {
    .id = "guilloche",
    .name = S_FACE_GUILLOCHE,
    .available = guilloche_available,
    .create = guilloche_create,
    .update = update,
    .destroy = destroy,
};

const face_def_t face_sunburst = {
    .id = "sunburst",
    .name = S_FACE_SUNBURST,
    .available = sunburst_available,
    .create = sunburst_create,
    .update = update,
    .destroy = destroy,
};
