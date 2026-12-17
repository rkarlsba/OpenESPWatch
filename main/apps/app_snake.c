/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * Snake. Swipe to steer, tap to start or resume, hold to pause. While the
 * game runs, a touch can only steer (never pause), so fast or sloppy swipes
 * are safe. Direction comes from the furthest point the finger reached,
 * which catches quick flicks the touch controller only samples a few
 * times. When paused or over, swiping right goes back to the app list.
 */

#include <stdlib.h>
#include <string.h>

#include "esp_random.h"

#include "settings.h"
#include "ui_apps.h"
#include "ui_icons.h"
#include "watch_fonts.h"

#define CELL     20
/* 360 x 380 px: the field's corners stay inside the display's rounded
 * corners (radius about 75 px). */
#define COLS     18
#define ROWS     19
#define MAX_LEN  (COLS * ROWS)
#define KEY_BEST "snake_best"

typedef struct { int8_t x, y; } pt_t;
typedef enum { ST_READY, ST_RUNNING, ST_PAUSED, ST_OVER } state_t;

static lv_obj_t *s_field, *s_score, *s_msg;
static lv_timer_t *s_timer = NULL;
static pt_t s_body[MAX_LEN];       /* ring buffer, head at s_head */
static int s_head, s_len;
static pt_t s_dir, s_next_dir, s_food;
static int s_points, s_best;
static state_t s_state;

static pt_t body(int i)  /* i = 0 is the head */
{
    return s_body[(s_head - i + MAX_LEN) % MAX_LEN];
}

static bool occupied(pt_t p)
{
    for (int i = 0; i < s_len; i++) {
        pt_t b = body(i);
        if (b.x == p.x && b.y == p.y) {
            return true;
        }
    }
    return false;
}

static void place_food(void)
{
    do {
        s_food.x = esp_random() % COLS;
        s_food.y = esp_random() % ROWS;
    } while (occupied(s_food));
}

static void update_texts(void)
{
    lv_label_set_text_fmt(s_score, tr(S_SNAKE_SCORE), s_points, s_best);
    switch (s_state) {
    case ST_READY:  lv_label_set_text(s_msg, tr(S_SNAKE_START)); break;
    case ST_PAUSED: lv_label_set_text(s_msg, tr(S_SNAKE_PAUSED)); break;
    case ST_OVER:   lv_label_set_text_fmt(s_msg, "%s\n%s", tr(S_SNAKE_OVER), tr(S_SNAKE_START)); break;
    default:        lv_label_set_text(s_msg, ""); break;
    }
}

static void reset(void)
{
    s_len = 4;
    s_head = s_len - 1;
    for (int i = 0; i < s_len; i++) {
        s_body[i] = (pt_t){ COLS / 2 - s_len + 1 + i, ROWS / 2 };
    }
    s_dir = s_next_dir = (pt_t){ 1, 0 };
    s_points = 0;
    place_food();
    lv_timer_set_period(s_timer, 220);
}

static void step(lv_timer_t *t)
{
    (void)t;
    if (s_state != ST_RUNNING) {
        return;
    }
    s_dir = s_next_dir;
    pt_t h = body(0);
    pt_t n = { h.x + s_dir.x, h.y + s_dir.y };
    bool grow = n.x == s_food.x && n.y == s_food.y;
    /* The tail moves away this step unless we grow, so it's not a hit. */
    if (n.x < 0 || n.x >= COLS || n.y < 0 || n.y >= ROWS || (occupied(n) &&
        !(n.x == body(s_len - 1).x && n.y == body(s_len - 1).y && !grow))) {
        s_state = ST_OVER;
        if (s_points > s_best) {
            s_best = s_points;
            uint16_t b = s_best;
            settings_set_blob(KEY_BEST, &b, sizeof(b));
        }
        update_texts();
        lv_obj_invalidate(s_field);
        return;
    }
    s_head = (s_head + 1) % MAX_LEN;
    s_body[s_head] = n;
    if (grow) {
        s_len++;
        s_points++;
        place_food();
        uint32_t period = 220 - s_points * 4;
        lv_timer_set_period(s_timer, period < 90 ? 90 : period);
        update_texts();
    }
    lv_obj_invalidate(s_field);
    lv_display_trigger_activity(NULL);   /* keep the screen on while playing */
}

static void draw_cell(lv_layer_t *layer, const lv_area_t *origin, pt_t p, uint32_t color, int inset, int radius)
{
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.bg_color = lv_color_hex(color);
    dsc.radius = radius;
    lv_area_t a = {
        .x1 = origin->x1 + p.x * CELL + inset, .y1 = origin->y1 + p.y * CELL + inset,
        .x2 = origin->x1 + (p.x + 1) * CELL - 1 - inset, .y2 = origin->y1 + (p.y + 1) * CELL - 1 - inset,
    };
    lv_draw_rect(layer, &dsc, &a);
}

static void field_draw_cb(lv_event_t *e)
{
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_area_t o;
    /* The event's own object: after snake_close() the field still draws
     * while the app slides out, and s_field is NULL by then. */
    lv_obj_get_coords(lv_event_get_target_obj(e), &o);
    draw_cell(layer, &o, s_food, 0xE53935, 3, LV_RADIUS_CIRCLE);
    for (int i = s_len - 1; i >= 0; i--) {
        uint32_t c = i == 0 ? 0xA5D6A7 : (s_state == ST_OVER ? 0x607D61 : 0x43A047);
        draw_cell(layer, &o, body(i), c, 1, 5);
    }
}

static void steer(int dx, int dy)
{
    if (abs(dx) > abs(dy)) {
        if (s_dir.x == 0) s_next_dir = (pt_t){ dx > 0 ? 1 : -1, 0 };
    } else {
        if (s_dir.y == 0) s_next_dir = (pt_t){ 0, dy > 0 ? 1 : -1 };
    }
}

static void tap(void)
{
    switch (s_state) {
    case ST_READY:
    case ST_OVER:
        reset();
        s_state = ST_RUNNING;
        break;
    case ST_PAUSED:
        s_state = ST_RUNNING;
        break;
    case ST_RUNNING:
        return;   /* pausing needs a long press */
    }
    update_texts();
    lv_obj_invalidate(s_field);
}

#define SWIPE_MIN 12   /* px; anything shorter is a tap */

static lv_point_t s_press;
static int s_dx, s_dy;          /* furthest displacement seen this touch */
static bool s_long;

static void touch_cb(lv_event_t *e)
{
    lv_indev_t *indev = lv_indev_active();
    if (!indev || !s_field) {   /* closed, still sliding out */
        return;
    }
    lv_point_t p;
    lv_indev_get_point(indev, &p);
    switch (lv_event_get_code(e)) {
    case LV_EVENT_PRESSED:
        s_press = p;
        s_dx = s_dy = 0;
        s_long = false;
        return;
    case LV_EVENT_PRESSING: {
        int dx = p.x - s_press.x, dy = p.y - s_press.y;
        if (dx * dx + dy * dy > s_dx * s_dx + s_dy * s_dy) {
            s_dx = dx;
            s_dy = dy;
        }
        return;
    }
    case LV_EVENT_LONG_PRESSED:
        if (s_state == ST_RUNNING && abs(s_dx) < SWIPE_MIN && abs(s_dy) < SWIPE_MIN) {
            s_long = true;
            s_state = ST_PAUSED;
            update_texts();
            lv_obj_invalidate(s_field);
        }
        return;
    case LV_EVENT_RELEASED: {
        int dx = p.x - s_press.x, dy = p.y - s_press.y;
        if (dx * dx + dy * dy > s_dx * s_dx + s_dy * s_dy) {
            s_dx = dx;
            s_dy = dy;
        }
        if (s_long) {
            return;
        }
        if (abs(s_dx) >= SWIPE_MIN || abs(s_dy) >= SWIPE_MIN) {
            if (s_state == ST_RUNNING) {
                steer(s_dx, s_dy);
            }
        } else {
            tap();
        }
        return;
    }
    default:
        return;
    }
}

/* Steering is handled in touch_cb; while playing, swipes must not
 * navigate away. */
static bool snake_gesture(lv_dir_t dir)
{
    (void)dir;
    return s_state == ST_RUNNING;
}

static void snake_open(lv_obj_t *root)
{
    uint16_t b = 0;
    size_t len = sizeof(b);
    s_best = settings_get_blob(KEY_BEST, &b, &len) ? b : 0;

    lv_obj_add_event_cb(root, touch_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(root, touch_cb, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(root, touch_cb, LV_EVENT_LONG_PRESSED, NULL);
    lv_obj_add_event_cb(root, touch_cb, LV_EVENT_RELEASED, NULL);

    s_score = lv_label_create(root);
    lv_obj_set_style_text_font(s_score, &watch_font_24, 0);
    lv_obj_align(s_score, LV_ALIGN_TOP_MID, 0, 14);

    s_field = lv_obj_create(root);
    lv_obj_remove_style_all(s_field);
    lv_obj_set_size(s_field, COLS * CELL, ROWS * CELL);
    lv_obj_align(s_field, LV_ALIGN_TOP_MID, 0, 54);
    lv_obj_set_style_bg_color(s_field, lv_color_hex(0x10161A), 0);
    lv_obj_set_style_bg_opa(s_field, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(s_field, lv_color_hex(0x2E3B44), 0);
    lv_obj_set_style_border_width(s_field, 2, 0);
    lv_obj_set_style_border_post(s_field, true, 0);
    lv_obj_remove_flag(s_field, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_field, field_draw_cb, LV_EVENT_DRAW_MAIN, NULL);

    s_msg = lv_label_create(root);
    lv_obj_set_style_text_font(s_msg, &watch_font_24, 0);
    lv_obj_set_style_text_align(s_msg, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(s_msg, 360);
    lv_label_set_long_mode(s_msg, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_align(s_msg, LV_ALIGN_CENTER, 0, 0);

    s_timer = lv_timer_create(step, 220, NULL);
    reset();
    s_state = ST_READY;
    update_texts();
}

static void snake_close(void)
{
    if (s_timer) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
    s_field = s_score = s_msg = NULL;
}

static bool snake_keep_awake(void)
{
    return s_state == ST_RUNNING;
}

const watch_app_t app_snake = {
    .keep_awake = snake_keep_awake,
    .name = S_APP_SNAKE,
    .icon = ui_icon_app_snake,
    .open = snake_open,
    .close = snake_close,
    .gesture = snake_gesture,
    .no_status_bar = true,
};
