/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * Two newer digital faces:
 *   modern  large hours in bold over minutes in a thin cut, in an accent
 *           colour from the palette; a ring that fills with the seconds;
 *           day and date on top, weather and battery below.
 *   nixie   four nixie tubes (hours above minutes) pre-rendered by
 *           tools/gen_vintage.py, one bitmap per lit digit; two neon dots
 *           blink the seconds.
 * Tap the date (modern) for the calendar.
 */

#include <stdio.h>
#include <string.h>

#include "face.h"
#include "vintage_assets.h"
#include "watch_fonts.h"

#include "assets.h"
#include "calendar.h"
#include "power.h"
#include "settings.h"
#include "ui_icons.h"
#include "steps.h"
#include "units.h"
#include "weather.h"

/* ---- modern ---- */

static const struct { const char *palette; uint32_t accent; } ACCENTS[] = {
    { "silver", 0x8AB4F8 }, { "rose", 0xF4A68A }, { "champagne", 0xE8C77A },
    { "blue", 0x4C8DFF }, { "green", 0x3DDC84 }, { "anthracite", 0xFF8A3D },
};

static lv_obj_t *s_arc, *s_hours, *s_mins, *s_date, *s_steps, *s_wx_icon, *s_wx_temp, *s_batt;
static uint32_t s_last_steps;
static int s_last_min = -1, s_last_mday = -1, s_last_batt_min = -1;
static uint32_t s_wx_gen;

static uint32_t accent(void)
{
    uint32_t c;
    if (face_palette_custom(&c)) {
        /* Bright enough to read on black. */
        int lum = ((c >> 16 & 0xFF) * 3 + (c >> 8 & 0xFF) * 6 + (c & 0xFF)) / 10;
        return lum < 110 ? face_mix(c, 0xFFFFFF, 110) : c;
    }
    const char *p = settings_palette();
    for (size_t i = 0; i < sizeof(ACCENTS) / sizeof(ACCENTS[0]); i++) {
        if (strcmp(p, ACCENTS[i].palette) == 0) return ACCENTS[i].accent;
    }
    return ACCENTS[0].accent;
}

static void date_click_cb(lv_event_t *e)
{
    (void)e;
    calendar_open();
}

static lv_obj_t *label(lv_obj_t *root, const lv_font_t *font, uint32_t color)
{
    lv_obj_t *l = lv_label_create(root);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_label_set_text(l, "");
    lv_obj_remove_flag(l, LV_OBJ_FLAG_CLICKABLE);
    return l;
}

/* n-th item of a comma-separated list. */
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

static void modern_create(lv_obj_t *root)
{
    uint32_t acc = accent();
    uint32_t chosen;
    bool own = face_hand_color(&chosen);
    if (own) acc = chosen;
    lv_obj_set_style_bg_color(root, lv_color_black(), 0);

    s_arc = lv_arc_create(root);
    lv_obj_set_size(s_arc, 384, 384);
    lv_obj_center(s_arc);
    lv_arc_set_rotation(s_arc, 270);
    lv_arc_set_bg_angles(s_arc, 0, 360);
    lv_arc_set_range(s_arc, 0, 60);
    lv_obj_remove_style(s_arc, NULL, LV_PART_KNOB);
    lv_obj_remove_flag(s_arc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_width(s_arc, 5, LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_arc, lv_color_hex(0x1E1E24), LV_PART_MAIN);
    lv_obj_set_style_arc_width(s_arc, 5, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(s_arc, lv_color_hex(acc), LV_PART_INDICATOR);

    /* The hand colour, if chosen, for both rows of digits and the ring. */
    s_hours = label(root, &watch_big_bold_130, own ? chosen : 0xFFFFFF);
    lv_obj_align(s_hours, LV_ALIGN_CENTER, 0, -64);
    s_mins = label(root, &watch_big_light_130, acc);
    lv_obj_align(s_mins, LV_ALIGN_CENTER, 0, 66);

    s_date = label(root, &watch_font_24, 0xC8C8D0);
    lv_obj_align(s_date, LV_ALIGN_TOP_MID, 0, 14);
    lv_obj_add_flag(s_date, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(s_date, 16);
    lv_obj_add_event_cb(s_date, date_click_cb, LV_EVENT_CLICKED, NULL);
    s_steps = label(root, &watch_font_20, 0x8A8A96);
    lv_obj_align(s_steps, LV_ALIGN_TOP_MID, 0, 46);
    s_last_steps = UINT32_MAX;

    lv_obj_t *brand = label(root, &watch_font_20, 0x6A6A76);
    lv_label_set_text(brand, "OpenESPWatch");
    lv_obj_align(brand, LV_ALIGN_CENTER, 0, 150);

    s_wx_icon = lv_image_create(root);
    lv_obj_align(s_wx_icon, LV_ALIGN_BOTTOM_LEFT, 34, -8);
    lv_obj_add_flag(s_wx_icon, LV_OBJ_FLAG_HIDDEN);
    s_wx_temp = label(root, &watch_font_24, 0xE8E8F0);
    lv_obj_align(s_wx_temp, LV_ALIGN_BOTTOM_LEFT, 84, -16);
    s_batt = label(root, &watch_font_24, 0xA0A0AC);
    lv_obj_align(s_batt, LV_ALIGN_BOTTOM_RIGHT, -34, -16);

    s_last_min = s_last_mday = s_last_batt_min = -1;
    s_wx_gen = weather_generation() - 1;
}

static void modern_update(const struct tm *t)
{
    lv_arc_set_value(s_arc, t->tm_sec == 0 ? 60 : t->tm_sec);
    int min = t->tm_hour * 60 + t->tm_min;
    if (min != s_last_min) {
        s_last_min = min;
        lv_label_set_text_fmt(s_hours, "%02d", t->tm_hour);
        lv_label_set_text_fmt(s_mins, "%02d", t->tm_min);
    }
    if (t->tm_mday != s_last_mday) {
        s_last_mday = t->tm_mday;
        char wd[12], mon[16];
        nth(tr(S_WEEKDAYS), t->tm_wday, wd, sizeof(wd));
        nth(tr(S_MONTHS), t->tm_mon, mon, sizeof(mon));
        lv_label_set_text_fmt(s_date, "%s %d. %s", wd, t->tm_mday, mon);
    }
    uint32_t steps = steps_today();
    if (steps != s_last_steps) {
        s_last_steps = steps;
        lv_label_set_text_fmt(s_steps, tr(S_STEPS_FMT), (unsigned long)steps);
    }
    if (weather_generation() != s_wx_gen) {
        s_wx_gen = weather_generation();
        weather_t wx;
        weather_get(&wx);
        if (wx.valid) {
            lv_image_set_src(s_wx_icon, ui_icon_weather(wx.icon, false));
            lv_obj_remove_flag(s_wx_icon, LV_OBJ_FLAG_HIDDEN);
            lv_label_set_text_fmt(s_wx_temp, "%d%s", units_temp(wx.temp10), units_temp_unit());
        }
    }
    if (min != s_last_batt_min) {
        s_last_batt_min = min;
        power_status_t p;
        power_read(&p);
        if (p.ok && p.battery_present) {
            int pc = p.battery_percent;
            const char *sym = p.charge == POWER_CHG_CHARGING ? LV_SYMBOL_CHARGE
                            : pc > 80 ? LV_SYMBOL_BATTERY_FULL : pc > 55 ? LV_SYMBOL_BATTERY_3
                            : pc > 30 ? LV_SYMBOL_BATTERY_2 : pc > 10 ? LV_SYMBOL_BATTERY_1
                            : LV_SYMBOL_BATTERY_EMPTY;
            lv_label_set_text_fmt(s_batt, "%s %d%%", sym, pc);
        }
    }
}

static void modern_destroy(void)
{
    s_arc = s_hours = s_mins = s_date = s_steps = s_wx_icon = s_wx_temp = s_batt = NULL;
}

const face_def_t face_modern = {
    .id = "modern",
    .name = S_FACE_MODERN,
    .create = modern_create,
    .update = modern_update,
    .destroy = modern_destroy,
};

/* ---- nixie ---- */

static const int TUBE_POS[4][2] = { NIXIE_TUBES };
static lv_image_dsc_t s_digit_dsc[10], s_nixie_bg_dsc;
static lv_obj_t *s_tube[4], *s_dot[2];
static int s_shown[4];

static void init_rgb565(lv_image_dsc_t *d, const uint8_t *data, int w, int h)
{
    memset(d, 0, sizeof(*d));
    d->header.magic = LV_IMAGE_HEADER_MAGIC;
    d->header.cf = LV_COLOR_FORMAT_RGB565;
    d->header.w = w;
    d->header.h = h;
    d->header.stride = w * 2;
    d->data_size = (uint32_t)(w * h * 2);
    d->data = data;
}

static bool nixie_available(void)
{
    char name[16];
    for (int i = 0; i < 10; i++) {
        snprintf(name, sizeof(name), "nixie_%d", i);
        if (!assets_get(name, NULL)) return false;
    }
    return assets_get("nixie_dial", NULL) != NULL;
}

static void nixie_create(lv_obj_t *root)
{
    char name[16];
    for (int i = 0; i < 10; i++) {
        snprintf(name, sizeof(name), "nixie_%d", i);
        init_rgb565(&s_digit_dsc[i], assets_get(name, NULL), NIXIE_TUBE_W, NIXIE_TUBE_H);
    }
    init_rgb565(&s_nixie_bg_dsc, assets_get("nixie_dial", NULL), 410, 502);
    lv_obj_t *bg = lv_image_create(root);
    lv_image_set_src(bg, &s_nixie_bg_dsc);
    lv_obj_remove_flag(bg, LV_OBJ_FLAG_CLICKABLE);
    face_tint(bg, LV_OPA_40);   /* colour on the dial */
    for (int i = 0; i < 4; i++) {
        s_tube[i] = lv_image_create(root);
        lv_obj_set_pos(s_tube[i], TUBE_POS[i][0], TUBE_POS[i][1]);
        lv_obj_remove_flag(s_tube[i], LV_OBJ_FLAG_CLICKABLE);
        face_tint_marks(s_tube[i]);   /* colour on the digits */
        s_shown[i] = -1;
    }
    /* Engraved on the front of the lower shelf. */
    lv_obj_t *brand = lv_label_create(root);
    lv_label_set_text(brand, "OpenESPWatch");
    lv_obj_set_style_text_font(brand, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(brand, lv_color_hex(0xE0C080), 0);
    lv_obj_set_style_text_opa(brand, LV_OPA_80, 0);
    lv_obj_align(brand, LV_ALIGN_TOP_MID, 0, 469);
    lv_obj_remove_flag(brand, LV_OBJ_FLAG_CLICKABLE);

    /* Neon dots between the rows, with a soft glow. */
    for (int i = 0; i < 2; i++) {
        lv_obj_t *d = lv_obj_create(root);
        lv_obj_remove_style_all(d);
        lv_obj_set_size(d, 10, 10);
        lv_obj_set_pos(d, 205 - 5 + (i ? 16 : -16), 248);
        lv_obj_set_style_radius(d, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
        uint32_t tint, glow = 0xFFB060, halo = 0xFF6A10;
        if (face_hand_color(&tint)) {
            glow = face_mix(glow, tint, 128);
            halo = face_mix(halo, tint, 160);
        }
        lv_obj_set_style_bg_color(d, lv_color_hex(glow), 0);
        lv_obj_set_style_shadow_width(d, 16, 0);
        lv_obj_set_style_shadow_spread(d, 2, 0);
        lv_obj_set_style_shadow_color(d, lv_color_hex(halo), 0);
        lv_obj_remove_flag(d, LV_OBJ_FLAG_CLICKABLE);
        s_dot[i] = d;
    }
}

static void nixie_update(const struct tm *t)
{
    int digits[4] = { t->tm_hour / 10, t->tm_hour % 10, t->tm_min / 10, t->tm_min % 10 };
    for (int i = 0; i < 4; i++) {
        if (digits[i] != s_shown[i]) {
            s_shown[i] = digits[i];
            lv_image_set_src(s_tube[i], &s_digit_dsc[digits[i]]);
        }
    }
    lv_opa_t opa = (t->tm_sec & 1) ? LV_OPA_20 : LV_OPA_COVER;
    for (int i = 0; i < 2; i++) {
        lv_obj_set_style_opa(s_dot[i], opa, 0);
    }
}

static void nixie_destroy(void)
{
    memset(s_tube, 0, sizeof(s_tube));
    memset(s_dot, 0, sizeof(s_dot));
}

const face_def_t face_nixie = {
    .id = "nixie",
    .name = S_FACE_NIXIE,
    .available = nixie_available,
    .create = nixie_create,
    .update = nixie_update,
    .destroy = nixie_destroy,
};
