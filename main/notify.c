/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * Phone notifications (e.g. Signal messages) forwarded by the Android app
 * over the paired BLE link (ble_wifi.c, characteristic ...0009).
 *
 * The newest message is shown as a full-screen card on top of everything;
 * a tap opens the Messages app. Messages that arrive while the card is open replace its
 * content and bump a counter. Nothing is stored beyond the open card, so
 * message text never outlives a reboot or a dismissal.
 */

#include "notify.h"

#include <string.h>

#include "freertos/FreeRTOS.h"
#include "esp_log.h"
#include "lvgl.h"

#include "screen_power.h"
#include "ui_apps.h"
#include "watch_fonts.h"

static const char *TAG = "notify";

#define APP_MAX    32
#define SENDER_MAX 96
#define TEXT_MAX   400

typedef struct {
    char app[APP_MAX];
    char sender[SENDER_MAX];
    char text[TEXT_MAX];
} note_t;

static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static note_t s_pending;
static bool s_has_pending;

static lv_obj_t *s_card, *s_lbl_app, *s_lbl_sender, *s_lbl_text;
static int s_count;
static bool s_seen_on;   /* the screen has been lit since the card opened */

/* Copy at most len bytes of src into dst (size n), cut at a UTF-8
 * character boundary and NUL-terminated. */
static void copy_field(char *dst, size_t n, const char *src, size_t len)
{
    if (len >= n) {
        len = n - 1;
        while (len > 0 && ((unsigned char)src[len] & 0xC0) == 0x80) {
            len--;
        }
    }
    memcpy(dst, src, len);
    dst[len] = '\0';
}

bool notify_post(const char *data, size_t len)
{
    const char *end = data + len;
    const char *t1 = memchr(data, '\t', len);
    const char *t2 = t1 ? memchr(t1 + 1, '\t', end - t1 - 1) : NULL;
    if (!t2) {
        return false;
    }
    note_t n;
    copy_field(n.app, sizeof(n.app), data, t1 - data);
    copy_field(n.sender, sizeof(n.sender), t1 + 1, t2 - t1 - 1);
    copy_field(n.text, sizeof(n.text), t2 + 1, end - t2 - 1);

    ESP_LOGI(TAG, "notification from %s", n.app);
    taskENTER_CRITICAL(&s_mux);
    s_pending = n;
    s_has_pending = true;
    taskEXIT_CRITICAL(&s_mux);
    memset(&n, 0, sizeof(n));
    screen_power_wake();
    return true;
}

#define CARD_MS 2000
static uint32_t s_card_tick;

static void close_card(void)
{
    if (s_card) {
        lv_obj_delete(s_card);
        s_card = NULL;
    }
    s_count = 0;
}

static void card_click_cb(lv_event_t *e)
{
    (void)e;
    close_card();
    ui_apps_close_all();
    ui_apps_open_side(&app_messages, -1);
}

static lv_obj_t *make_label(lv_obj_t *parent, const lv_font_t *font, uint32_t color)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_width(l, LV_PCT(100));
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
    lv_obj_remove_flag(l, LV_OBJ_FLAG_CLICKABLE);
    return l;
}

static void open_card(void)
{
    s_card = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(s_card);
    lv_obj_set_size(s_card, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(s_card, lv_color_hex(0x101018), 0);
    lv_obj_set_style_bg_opa(s_card, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_hor(s_card, 34, 0);
    lv_obj_set_style_pad_ver(s_card, 40, 0);
    lv_obj_set_style_pad_row(s_card, 10, 0);
    lv_obj_set_flex_flow(s_card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(s_card, LV_DIR_VER);
    lv_obj_add_flag(s_card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_card, card_click_cb, LV_EVENT_SHORT_CLICKED, NULL);

    s_lbl_app = make_label(s_card, &watch_font_20, 0x5A8DEE);
    s_lbl_sender = make_label(s_card, &watch_font_32, 0xFFFFFF);
    s_lbl_text = make_label(s_card, &watch_font_24, 0xD8D8E0);
}

static void timer_cb(lv_timer_t *t)
{
    (void)t;
    note_t n;
    bool has;
    taskENTER_CRITICAL(&s_mux);
    has = s_has_pending;
    if (has) {
        n = s_pending;
        memset(&s_pending, 0, sizeof(s_pending));
        s_has_pending = false;
    }
    taskEXIT_CRITICAL(&s_mux);

    if (!has) {
        /* A glimpse only: CARD_MS after the screen has come on (the wake
         * is asynchronous), or sooner if it goes dark. Tap it for the
         * messages panel; otherwise it's under swipe right. */
        if (s_card) {
            if (screen_power_is_on()) {
                if (!s_seen_on) s_card_tick = lv_tick_get();
                s_seen_on = true;
                if (lv_tick_elaps(s_card_tick) > CARD_MS) close_card();
            } else if (s_seen_on) {
                close_card();
            }
        }
        return;
    }
    if (!s_card) {
        open_card();
        s_seen_on = false;
    }
    s_card_tick = lv_tick_get();   /* a new message restarts the glimpse */
    s_count++;
    if (s_count > 1) {
        lv_label_set_text_fmt(s_lbl_app, "%s  (%d)", n.app, s_count);
    } else {
        lv_label_set_text(s_lbl_app, n.app);
    }
    lv_label_set_text(s_lbl_sender, n.sender);
    lv_label_set_text(s_lbl_text, n.text);
    lv_obj_scroll_to_y(s_card, 0, LV_ANIM_OFF);
    memset(&n, 0, sizeof(n));
}

void notify_ui_init(void)
{
    lv_timer_create(timer_cb, 150, NULL);
}
