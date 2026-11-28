/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * Digital faces, drawn at runtime with segment fonts (DSEG):
 *   lcd  an early-eighties LCD watch: grey-green panel, italic segments
 *        with the unlit ones faintly visible, day and date on top,
 *        small seconds.
 *   led  a seventies red LED watch: gold case, dark red window, glowing
 *        segments and a blinking colon.
 * Tap the date for the calendar.
 */

#include <stdio.h>

#include "face.h"
#include "watch_fonts.h"

#include "calendar.h"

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

static void reset(void)
{
    s_time = s_sec = s_date = s_day = NULL;
    s_last_min = s_last_mday = s_blink = -1;
}

static void tappable(lv_obj_t *o)
{
    lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(o, 16);
    lv_obj_add_event_cb(o, date_click_cb, LV_EVENT_CLICKED, NULL);
}

/* ---- lcd ---- */

#define LCD_INK 0x1C2119

static void lcd_create(lv_obj_t *root)
{
    reset();
    lv_obj_set_style_bg_color(root, lv_color_hex(0x0E0F11), 0);
    caption(root, &watch_font_32, 0xF2F2F2, "rorawatch", LV_ALIGN_TOP_MID, 0, 26);
    caption(root, &watch_font_20, 0xB4B4B4, "LIGHT", LV_ALIGN_TOP_LEFT, 26, 80);
    caption(root, &watch_font_20, 0xC9A24C, "ALARM CHRONOGRAPH", LV_ALIGN_TOP_RIGHT, -26, 80);

    box(root, 16, 114, 378, 266, 18, 0x24272B, 2, 0x3C4046);
    lv_obj_t *lcd = box(root, 30, 128, 350, 238, 8, 0xB1BBA2, 0, 0);
    lv_obj_set_style_bg_grad_color(lcd, lv_color_hex(0x939D86), 0);
    lv_obj_set_style_bg_grad_dir(lcd, LV_GRAD_DIR_VER, 0);

    const lv_opa_t ghost = 34;
    s_day = segments(lcd, &watch_seg14i_40, LCD_INK, ghost, "~~", LV_ALIGN_TOP_LEFT, 16, 14);
    s_date = segments(lcd, &watch_seg7i_44, LCD_INK, ghost, "88", LV_ALIGN_TOP_RIGHT, -16, 12);
    tappable(s_date);
    s_time = segments(lcd, &watch_seg7i_88, LCD_INK, ghost, "88:88", LV_ALIGN_TOP_LEFT, 14, 80);
    s_sec = segments(lcd, &watch_seg7i_44, LCD_INK, ghost, "88", LV_ALIGN_BOTTOM_RIGHT, -16, -12);
    lv_obj_t *l = text(lcd, &watch_font_20, LCD_INK, LV_OPA_80, "24H");
    lv_obj_align(l, LV_ALIGN_BOTTOM_LEFT, 18, -16);

    caption(root, &watch_font_20, 0x5A8AD0, "WATER   WR   RESIST", LV_ALIGN_TOP_MID, 0, 398);
    caption(root, &watch_font_20, 0x8A8A8A, "LCD", LV_ALIGN_TOP_MID, 0, 436);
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
    caption(root, &watch_font_24, LED_GOLD, "rorawatch", LV_ALIGN_TOP_MID, 0, 72);

    lv_obj_t *win = box(root, 40, 146, 330, 210, 32, 0x140303, 2, 0x2E0A0A);
    const lv_opa_t ghost = 26;
    s_time = segments(win, &watch_seg7_80, LED_RED, ghost, "88:88", LV_ALIGN_TOP_MID, 0, 30);
    s_date = segments(win, &watch_seg7_40, 0xB0200E, ghost, "88", LV_ALIGN_BOTTOM_LEFT, 34, -22);
    tappable(s_date);
    s_sec = segments(win, &watch_seg7_40, LED_RED, ghost, "88", LV_ALIGN_BOTTOM_RIGHT, -34, -22);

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
