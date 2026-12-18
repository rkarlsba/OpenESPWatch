/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * "pride" and "pride_analog": a pride flag over the whole screen. The
 * digital face has the time in a dark, see-through panel so it reads on
 * every flag; the analog one has outlined white hands. Drawn at run time
 * (stripes, and triangles for the Progress chevron), no bitmaps. Hold the
 * face in the face chooser to pick the flag and the transitions.
 */

#include <stdbool.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "face.h"
#include "watch_fonts.h"

#include "calendar.h"
#include "settings.h"
#include "ui_chooser.h"

#define W 410
#define H 502

typedef struct {
    i18n_str_t name;
    uint8_t n;
    uint32_t colour[7];
    uint8_t weight[7];       /* relative stripe heights */
} flag_t;

static const flag_t FLAGS[] = {
    { S_FLAG_RAINBOW, 6, { 0xE40303, 0xFF8C00, 0xFFED00, 0x008026, 0x24408E, 0x732982 }, { 1, 1, 1, 1, 1, 1 } },
    { S_FLAG_PROGRESS, 6, { 0xE40303, 0xFF8C00, 0xFFED00, 0x008026, 0x24408E, 0x732982 }, { 1, 1, 1, 1, 1, 1 } },
    { S_FLAG_TRANS, 5, { 0x5BCEFA, 0xF5A9B8, 0xFFFFFF, 0xF5A9B8, 0x5BCEFA }, { 1, 1, 1, 1, 1 } },
    { S_FLAG_BI, 3, { 0xD60270, 0x9B4F96, 0x0038A8 }, { 2, 1, 2 } },
    { S_FLAG_PAN, 3, { 0xFF218C, 0xFFD800, 0x21B1FF }, { 1, 1, 1 } },
    { S_FLAG_NONBINARY, 4, { 0xFCF434, 0xFFFFFF, 0x9C59D1, 0x2C2C2C }, { 1, 1, 1, 1 } },
    { S_FLAG_LESBIAN, 7, { 0xD52D00, 0xEF7627, 0xFF9A56, 0xFFFFFF, 0xD162A4, 0xB55690, 0xA30262 }, { 1, 1, 1, 1, 1, 1, 1 } },
    { S_FLAG_ACE, 4, { 0x000000, 0xA3A3A3, 0xFFFFFF, 0x800080 }, { 1, 1, 1, 1 } },
};
#define NFLAGS (int)(sizeof(FLAGS) / sizeof(FLAGS[0]))
#define PROGRESS 1

/* The Progress chevron, outermost first: black, brown, light blue, pink,
 * white; parallel arms, each band CHEVRON_BAND wide. */
static const uint32_t CHEVRON[] = { 0x000000, 0x613915, 0x5BCEFA, 0xF5A9B8, 0xFFFFFF };
#define CHEVRON_TIP   232
#define CHEVRON_BAND  34

#define CX (W / 2)
#define CY (H / 2)
#define DIAL_R 190

/* Analog style: each hand is a dark outline line under a white one. */
enum { HOUR, MIN, SEC, NHANDS };
static const struct { int width, length, tail; } HANDS[NHANDS] = {
    { 12, 110, 18 }, { 8, 165, 22 }, { 3, 175, 34 },
};

static lv_obj_t *s_root, *s_box, *s_hours, *s_mins, *s_date;
static lv_obj_t *s_hand[NHANDS][2];
static lv_point_precise_t s_pts[NHANDS][2];
static lv_point_precise_t s_tick_pts[12][2];
static int s_last_min = -1, s_last_mday = -1;

static int flag_index(void)
{
    uint8_t v = 0;
    size_t len = 1;
    if (!settings_get_blob("pride_flag", &v, &len) || len != 1 || v >= NFLAGS) v = 0;
    return v;
}

/* Soft transitions between the stripes; on unless turned off. */
static bool soft(void)
{
    uint8_t v = 1;
    size_t len = 1;
    if (!settings_get_blob("pride_soft", &v, &len) || len != 1) v = 1;
    return v != 0;
}

/* Two faces share this file: "pride" with digits, "pride_analog" with
 * hands. Both use the same flag and transition choices. */
static bool s_analog;

static lv_obj_t *rect(lv_obj_t *parent, int x, int y, int w, int h, uint32_t colour)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_color(o, lv_color_hex(colour), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    return o;
}

static void chevron_cb(lv_event_t *e)
{
    lv_obj_t *o = lv_event_get_current_target(e);
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_area_t a;
    lv_obj_get_coords(o, &a);
    lv_draw_triangle_dsc_t d;
    for (int i = 0; i < (int)(sizeof(CHEVRON) / sizeof(CHEVRON[0])); i++) {
        lv_draw_triangle_dsc_init(&d);
        int tip = CHEVRON_TIP - i * CHEVRON_BAND;
        d.color = lv_color_hex(CHEVRON[i]);
        d.opa = LV_OPA_COVER;
        d.p[0].x = a.x1 + tip - CHEVRON_TIP;
        d.p[0].y = a.y1;
        d.p[1].x = a.x1 + tip;
        d.p[1].y = a.y1 + H / 2;
        d.p[2].x = a.x1 + tip - CHEVRON_TIP;
        d.p[2].y = a.y1 + H;
        lv_draw_triangle(layer, &d);
    }
}

static lv_obj_t *label(lv_obj_t *parent, const lv_font_t *font)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_white(), 0);
    lv_label_set_text(l, "");
    lv_obj_remove_flag(l, LV_OBJ_FLAG_CLICKABLE);
    return l;
}

static void date_click_cb(lv_event_t *e)
{
    (void)e;
    calendar_open();
}

static lv_obj_t *line(lv_obj_t *parent, lv_point_precise_t *pts, int width, lv_color_t c, lv_opa_t opa)
{
    lv_obj_t *l = lv_line_create(parent);
    lv_obj_set_style_line_width(l, width, 0);
    lv_obj_set_style_line_color(l, c, 0);
    lv_obj_set_style_line_opa(l, opa, 0);
    lv_obj_set_style_line_rounded(l, true, 0);
    lv_obj_remove_flag(l, LV_OBJ_FLAG_CLICKABLE);
    if (pts) lv_line_set_points(l, pts, 2);
    return l;
}

static lv_obj_t *dot(lv_obj_t *parent, int d, lv_color_t c, lv_opa_t opa)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, d, d);
    lv_obj_set_pos(o, CX - d / 2, CY - d / 2);
    lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(o, c, 0);
    lv_obj_set_style_bg_opa(o, opa, 0);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    return o;
}

/* Hands over the flag: twelve outlined marks and the name, no date. */
static void build_analog(void)
{
    s_date = NULL;
    for (int i = 0; i < 12; i++) {
        float a = i * 30.0f * (float)M_PI / 180.0f;
        int in = i % 3 == 0 ? DIAL_R - 34 : DIAL_R - 18;
        s_tick_pts[i][0].x = CX + sinf(a) * in;
        s_tick_pts[i][0].y = CY - cosf(a) * in;
        s_tick_pts[i][1].x = CX + sinf(a) * DIAL_R;
        s_tick_pts[i][1].y = CY - cosf(a) * DIAL_R;
        int w = i % 3 == 0 ? 8 : 5;
        line(s_box, s_tick_pts[i], w + 4, lv_color_black(), LV_OPA_50);
        line(s_box, s_tick_pts[i], w, lv_color_white(), LV_OPA_COVER);
    }

    /* OpenESPWatch pressed into the flag: dark text over a faint light
     * edge one pixel lower; dark reads on every stripe, yellow too. */
    for (int i = 0; i < 2; i++) {
        lv_obj_t *b = label(s_box, &watch_font_24);
        lv_label_set_text(b, "OpenESPWatch");
        lv_obj_set_style_text_color(b, i ? lv_color_black() : lv_color_white(), 0);
        lv_obj_set_style_text_opa(b, i ? LV_OPA_70 : LV_OPA_30, 0);
        lv_obj_align(b, LV_ALIGN_CENTER, 0, i ? -90 : -89);
    }

    for (int h = 0; h < NHANDS; h++) {
        s_hand[h][0] = line(s_box, NULL, HANDS[h].width + 4, lv_color_black(), LV_OPA_60);
        s_hand[h][1] = line(s_box, NULL, HANDS[h].width, lv_color_white(), LV_OPA_COVER);
    }
    dot(s_box, 22, lv_color_black(), LV_OPA_60);
    dot(s_box, 16, lv_color_white(), LV_OPA_COVER);
    s_last_min = s_last_mday = -1;
}

static void set_hand(int h, float deg)
{
    float a = deg * (float)M_PI / 180.0f;
    float sx = sinf(a), cy = cosf(a);
    s_pts[h][0].x = CX - sx * HANDS[h].tail;
    s_pts[h][0].y = CY + cy * HANDS[h].tail;
    s_pts[h][1].x = CX + sx * HANDS[h].length;
    s_pts[h][1].y = CY - cy * HANDS[h].length;
    lv_line_set_points(s_hand[h][0], s_pts[h], 2);
    lv_line_set_points(s_hand[h][1], s_pts[h], 2);
}

static void build(void)
{
    const flag_t *f = &FLAGS[flag_index()];
    s_box = lv_obj_create(s_root);
    lv_obj_remove_style_all(s_box);
    lv_obj_set_size(s_box, W, H);
    lv_obj_remove_flag(s_box, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    int total = 0;
    for (int i = 0; i < f->n; i++) total += f->weight[i];
    int y = 0, top[8];
    for (int i = 0; i < f->n; i++) {
        int h = i == f->n - 1 ? H - y : H * f->weight[i] / total;
        rect(s_box, 0, y, W, h, f->colour[i]);
        top[i] = y;
        y += h;
    }
    top[f->n] = H;
    if (soft()) {
        /* A vertical gradient over each border, 60 % of the thinner
         * neighbour, so the middle of every stripe keeps its colour. */
        for (int i = 0; i + 1 < f->n; i++) {
            int h1 = top[i + 1] - top[i], h2 = top[i + 2] - top[i + 1];
            int band = (h1 < h2 ? h1 : h2) * 6 / 10;
            lv_obj_t *g = rect(s_box, 0, top[i + 1] - band / 2, W, band, f->colour[i]);
            lv_obj_set_style_bg_grad_color(g, lv_color_hex(f->colour[i + 1]), 0);
            lv_obj_set_style_bg_grad_dir(g, LV_GRAD_DIR_VER, 0);
        }
    }
    if (f == &FLAGS[PROGRESS]) {
        lv_obj_t *c = lv_obj_create(s_box);
        lv_obj_remove_style_all(c);
        lv_obj_set_size(c, W, H);
        lv_obj_remove_flag(c, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_event_cb(c, chevron_cb, LV_EVENT_DRAW_MAIN, NULL);
    }

    s_hours = s_mins = NULL;
    memset(s_hand, 0, sizeof(s_hand));
    if (s_analog) {
        build_analog();
        return;
    }

    /* The time, readable on any flag. */
    lv_obj_t *panel = lv_obj_create(s_box);
    lv_obj_remove_style_all(panel);
    lv_obj_set_size(panel, 280, 360);
    lv_obj_center(panel);
    lv_obj_set_style_radius(panel, 40, 0);
    lv_obj_set_style_bg_color(panel, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(panel, LV_OPA_50, 0);
    lv_obj_remove_flag(panel, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    s_date = label(panel, &watch_font_24);
    lv_obj_align(s_date, LV_ALIGN_TOP_MID, 0, 14);
    lv_obj_add_flag(s_date, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(s_date, 16);
    lv_obj_add_event_cb(s_date, date_click_cb, LV_EVENT_CLICKED, NULL);
    s_hours = label(panel, &watch_big_bold_130);
    lv_obj_align(s_hours, LV_ALIGN_CENTER, 0, -56);
    s_mins = label(panel, &watch_big_light_130);
    lv_obj_align(s_mins, LV_ALIGN_CENTER, 0, 70);
    lv_obj_t *brand = label(panel, &watch_font_20);
    lv_obj_set_style_text_color(brand, lv_color_hex(0xD0D0D0), 0);
    lv_label_set_text(brand, "OpenESPWatch");
    lv_obj_align(brand, LV_ALIGN_BOTTOM_MID, 0, -14);
    s_last_min = s_last_mday = -1;
}

static void start(lv_obj_t *root, bool analog)
{
    s_root = root;
    s_analog = analog;
    lv_obj_set_style_bg_color(root, lv_color_black(), 0);
    build();
}

static void create(lv_obj_t *root) { start(root, false); }
static void create_analog(lv_obj_t *root) { start(root, true); }

static void nth(const char *list, int n, char *out, size_t len)
{
    for (int i = 0; i < n && list; i++) {
        list = strchr(list, ',');
        if (list) list++;
    }
    size_t k = 0;
    if (list) {
        const char *end = strchr(list, ',');
        k = end ? (size_t)(end - list) : strlen(list);
        if (k >= len) k = len - 1;
        memcpy(out, list, k);
    }
    out[k] = '\0';
}

static void update(const struct tm *t)
{
    if (!s_box) return;
    if (s_hand[HOUR][0]) {
        set_hand(HOUR, (t->tm_hour % 12) * 30.0f + t->tm_min * 0.5f);
        set_hand(MIN, t->tm_min * 6.0f + t->tm_sec * 0.1f);
        set_hand(SEC, t->tm_sec * 6.0f);
    }
    int min = t->tm_hour * 60 + t->tm_min;
    if (s_hours && min != s_last_min) {
        s_last_min = min;
        lv_label_set_text_fmt(s_hours, "%02d", t->tm_hour);
        lv_label_set_text_fmt(s_mins, "%02d", t->tm_min);
    }
    if (s_date && t->tm_mday != s_last_mday) {
        s_last_mday = t->tm_mday;
        char wd[12], mon[16];
        nth(tr(S_WEEKDAYS), t->tm_wday, wd, sizeof(wd));
        nth(tr(S_MONTHS), t->tm_mon, mon, sizeof(mon));
        lv_label_set_text_fmt(s_date, "%s %d. %s", wd, t->tm_mday, mon);
    }
}

static void destroy(void)
{
    s_root = s_box = s_hours = s_mins = s_date = NULL;
    memset(s_hand, 0, sizeof(s_hand));
}

/* The flags, then one entry that shows and toggles the transitions. */
static const char *flag_name(int i)
{
    if (i == NFLAGS) return tr(soft() ? S_PRIDE_SOFT : S_PRIDE_SHARP);
    return tr(FLAGS[i].name);
}

static void options(void);

static void reopen_cb(void *arg)
{
    (void)arg;
    options();
}

static void flag_pick(int i)
{
    uint8_t v = i;
    if (i == NFLAGS) {
        v = !soft();
        settings_set_blob("pride_soft", &v, 1);
        lv_async_call(reopen_cb, NULL);
    } else {
        settings_set_blob("pride_flag", &v, 1);
    }
    if (!s_root || !s_box) return;
    lv_obj_delete(s_box);
    s_box = s_hours = s_mins = s_date = NULL;
    build();
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    update(&tm);
}

static void options(void)
{
    ui_chooser_show(tr(S_PRIDE_FLAG), NFLAGS + 1, flag_name, NULL, flag_index(), flag_pick);
}

const face_def_t face_pride = {
    .id = "pride",
    .name = S_FACE_PRIDE,
    .create = create,
    .update = update,
    .destroy = destroy,
    .options = options,
};

const face_def_t face_pride_analog = {
    .id = "pride_analog",
    .name = S_FACE_PRIDE_ANALOG,
    .create = create_analog,
    .update = update,
    .destroy = destroy,
    .options = options,
};
