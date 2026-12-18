/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * Digital faces, drawn at runtime with segment fonts (DSEG):
 *   lcd  Casio-style LCD: printed bezel, metal frame, grey-green panel,
 *        italic segments with the unlit ones faintly visible, day and
 *        date on top, small seconds, ALM/SIG indicators for the alarms
 *        and the hourly chime.
 *   led  a seventies red LED watch: gold case, dark red window, glowing
 *        segments and a blinking colon.
 * Tap the date for the calendar.
 */

#include <stdio.h>

#include "face.h"
#include "watch_fonts.h"

#include "calendar.h"
#include "chrono.h"

static lv_obj_t *s_time, *s_sec, *s_date, *s_day;
static int s_last_min, s_last_mday, s_blink;

static const char *const DAYS[7] = { "SU", "MO", "TU", "WE", "TH", "FR", "SA" };

static void date_click_cb(lv_event_t *e)
{
    (void)e;
    calendar_open();
}

static lv_obj_t *box(lv_obj_t *parent, int x, int y, int w, int h, int radius, uint32_t bg, int border, uint32_t bc)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_radius(o, radius, 0);
    if (bg != 0xFFFFFFFF) {
        lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(o, lv_color_hex(bg), 0);
    }
    if (border) {
        lv_obj_set_style_border_width(o, border, 0);
        lv_obj_set_style_border_color(o, lv_color_hex(bc), 0);
    }
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    return o;
}

static lv_obj_t *text(lv_obj_t *parent, const lv_font_t *font, uint32_t color, lv_opa_t opa, const char *t)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_obj_set_style_text_opa(l, opa, 0);
    lv_label_set_text(l, t);
    lv_obj_remove_flag(l, LV_OBJ_FLAG_CLICKABLE);
    return l;
}

/* A segment readout: the unlit segments ("ghost") under the lit ones. */
static lv_obj_t *segments(lv_obj_t *parent, const lv_font_t *font, uint32_t color, lv_opa_t ghost_opa,
                          const char *ghost, lv_align_t align, int x, int y)
{
    lv_obj_t *g = text(parent, font, color, ghost_opa, ghost);
    lv_obj_align(g, align, x, y);
    lv_obj_t *l = text(parent, font, color, LV_OPA_COVER, "");
    lv_obj_align(l, align, x, y);
    return l;
}

static void caption(lv_obj_t *root, const lv_font_t *font, uint32_t color, const char *t, lv_align_t align, int x, int y)
{
    lv_obj_t *l = text(root, font, color, LV_OPA_COVER, t);
    lv_obj_align(l, align, x, y);
}

static lv_obj_t *s_alm, *s_sig;

static void reset(void)
{
    s_time = s_sec = s_date = s_day = s_alm = s_sig = NULL;
    s_last_min = s_last_mday = s_blink = -1;
}

static void tappable(lv_obj_t *o)
{
    lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(o, 16);
    lv_obj_add_event_cb(o, date_click_cb, LV_EVENT_CLICKED, NULL);
}

/* ---- lcd ---- */

#define LCD_INK s_ink
static uint32_t s_ink = 0x1C2119;

/* An indicator printed in the panel, lit (dark) or faint like an unlit segment. */
static lv_obj_t *indicator(lv_obj_t *lcd, const char *t, lv_align_t al, int x, int y)
{
    lv_obj_t *l = text(lcd, &watch_font_20, LCD_INK, 34, t);
    lv_obj_align(l, al, x, y);
    return l;
}

static void lcd_create(lv_obj_t *root)
{
    reset();
    lv_obj_set_style_bg_color(root, lv_color_hex(0x101114), 0);
    caption(root, &watch_font_32, 0xF4F4F4, "OpenESPWatch", LV_ALIGN_TOP_MID, 0, 20);
    /* The printed bezel: button names in the corners, the model line. */
    caption(root, &watch_font_20, 0xB8B8B8, "LIGHT", LV_ALIGN_TOP_LEFT, 22, 66);
    caption(root, &watch_font_20, 0xB8B8B8, "ALARM", LV_ALIGN_TOP_RIGHT, -22, 66);
    lv_obj_t *line = box(root, 22, 94, 366, 3, 1, 0xD6402E, 0, 0);
    (void)line;
    caption(root, &watch_font_20, 0xE8C25A, "ALARM CHRONOGRAPH", LV_ALIGN_TOP_MID, 0, 102);

    /* Brushed metal frame around the panel. */
    lv_obj_t *frame = box(root, 14, 136, 382, 250, 20, 0xA7ABB2, 0, 0);
    lv_obj_set_style_bg_grad_color(frame, lv_color_hex(0x5E6269), 0);
    lv_obj_set_style_bg_grad_dir(frame, LV_GRAD_DIR_VER, 0);
    box(root, 22, 144, 366, 234, 14, 0x16171A, 0, 0);
    /* The panel's backlight takes the dial colour. */
    /* The dial colour lights the panel; the hand colour is the segments'
     * (kept dark enough to read on the panel). */
    uint32_t tint, top = 0xB7C2A6, bottom = 0x8F9A80;
    s_ink = 0x1C2119;
    if (face_tint_color(&tint)) {
        top = face_mix(top, tint, 100);
        bottom = face_mix(bottom, tint, 100);
    }
    if (face_hand_color(&tint)) s_ink = face_mix(tint, 0x000000, 90);
    lv_obj_t *lcd = box(root, 30, 152, 350, 218, 8, top, 0, 0);
    lv_obj_set_style_bg_grad_color(lcd, lv_color_hex(bottom), 0);
    lv_obj_set_style_bg_grad_dir(lcd, LV_GRAD_DIR_VER, 0);

    const lv_opa_t ghost = 30;
    s_day = segments(lcd, &watch_seg14i_40, LCD_INK, ghost, "~~", LV_ALIGN_TOP_LEFT, 14, 12);
    s_date = segments(lcd, &watch_seg7i_44, LCD_INK, ghost, "88", LV_ALIGN_TOP_RIGHT, -14, 10);
    tappable(s_date);
    s_alm = indicator(lcd, "ALM", LV_ALIGN_TOP_MID, -6, 8);
    s_sig = indicator(lcd, "SIG", LV_ALIGN_TOP_MID, -6, 32);
    s_time = segments(lcd, &watch_seg7i_88, LCD_INK, ghost, "88:88", LV_ALIGN_BOTTOM_LEFT, 8, -14);
    s_sec = segments(lcd, &watch_seg7i_44, LCD_INK, ghost, "88", LV_ALIGN_BOTTOM_RIGHT, -12, -14);
    indicator(lcd, "24H", LV_ALIGN_BOTTOM_RIGHT, -16, -64);
    lv_obj_set_style_text_opa(lv_obj_get_child(lcd, -1), LV_OPA_80, 0);

    caption(root, &watch_font_20, 0xB8B8B8, "MODE", LV_ALIGN_TOP_LEFT, 22, 396);
    caption(root, &watch_font_20, 0xB8B8B8, "START", LV_ALIGN_TOP_RIGHT, -22, 396);
    lv_obj_t *wr = box(root, 160, 430, 90, 30, 4, 0xFFFFFFFF, 2, 0x5A8AD0);
    lv_obj_t *wrt = text(wr, &watch_font_20, 0x5A8AD0, LV_OPA_COVER, "WR");
    lv_obj_center(wrt);
    caption(root, &watch_font_20, 0x5A8AD0, "WATER", LV_ALIGN_TOP_LEFT, 66, 434);
    caption(root, &watch_font_20, 0x5A8AD0, "RESIST", LV_ALIGN_TOP_RIGHT, -60, 434);
}

/* ---- led ---- */

#define LED_RED 0xFF3418
#define LED_GOLD 0xC9A55A

static void led_create(lv_obj_t *root)
{
    reset();
    lv_obj_set_style_bg_color(root, lv_color_black(), 0);
    lv_obj_t *frame = box(root, 12, 22, 386, 458, 70, 0xFFFFFFFF, 4, LED_GOLD);
    lv_obj_set_style_border_opa(frame, LV_OPA_80, 0);
    caption(root, &watch_font_24, LED_GOLD, "OpenESPWatch", LV_ALIGN_TOP_MID, 0, 72);

    /* Red LEDs, or the dial colour. */
    /* The hand colour lights the LEDs; the dial colour, the window. */
    uint32_t led = LED_RED, dim = 0xB0200E, tint, win_bg = 0x140303, win_rim = 0x2E0A0A;
    if (face_hand_color(&tint)) {
        led = tint;
        dim = face_mix(tint, 0x000000, 70);
    }
    if (face_tint_color(&tint)) {
        win_bg = face_mix(0x080808, tint, 60);
        win_rim = face_mix(0x202020, tint, 120);
    }
    lv_obj_t *win = box(root, 40, 146, 330, 210, 32, win_bg, 2, win_rim);
    const lv_opa_t ghost = 26;
    s_time = segments(win, &watch_seg7_80, led, ghost, "88:88", LV_ALIGN_TOP_MID, 0, 30);
    s_date = segments(win, &watch_seg7_40, dim, ghost, "88", LV_ALIGN_BOTTOM_LEFT, 34, -22);
    tappable(s_date);
    s_sec = segments(win, &watch_seg7_40, led, ghost, "88", LV_ALIGN_BOTTOM_RIGHT, -34, -22);

    caption(root, &watch_font_20, LED_GOLD, "SOLID  STATE", LV_ALIGN_TOP_MID, 0, 392);
}

static void update(const struct tm *t)
{
    char buf[8];
    /* The LED colon blinks; the LCD's stays lit. */
    int blink = s_day ? 0 : (t->tm_sec & 1);
    int min = t->tm_hour * 60 + t->tm_min;
    if (min != s_last_min || blink != s_blink) {
        s_last_min = min;
        s_blink = blink;
        /* "!" is a blank digit: no leading zero on the hour. */
        snprintf(buf, sizeof(buf), "%c%d%c%02d", t->tm_hour < 10 ? '!' : '0' + t->tm_hour / 10,
                 t->tm_hour % 10, blink ? ' ' : ':', t->tm_min);
        lv_label_set_text(s_time, buf);
    }
    if (s_alm) lv_obj_set_style_text_opa(s_alm, chrono_any_alarm() ? LV_OPA_COVER : 34, 0);
    if (s_sig) lv_obj_set_style_text_opa(s_sig, chrono_chime() ? LV_OPA_COVER : 34, 0);
    snprintf(buf, sizeof(buf), "%02d", t->tm_sec);
    lv_label_set_text(s_sec, buf);
    if (t->tm_mday != s_last_mday) {
        s_last_mday = t->tm_mday;
        snprintf(buf, sizeof(buf), "%c%d", t->tm_mday < 10 ? '!' : '0' + t->tm_mday / 10, t->tm_mday % 10);
        lv_label_set_text(s_date, buf);
        if (s_day) lv_label_set_text(s_day, DAYS[t->tm_wday % 7]);
    }
}

static void destroy(void)
{
    reset();
}

const face_def_t face_lcd = {
    .id = "lcd",
    .name = S_FACE_LCD,
    .create = lcd_create,
    .update = update,
    .destroy = destroy,
};

const face_def_t face_led = {
    .id = "led",
    .name = S_FACE_LED,
    .create = led_create,
    .update = update,
    .destroy = destroy,
};
