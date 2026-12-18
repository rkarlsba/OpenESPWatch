/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * Phone notifications (e.g. Signal or Messenger messages) forwarded by the
 * Android app over the paired BLE link (ble_wifi.c, characteristic ...0009).
 *
 * They don't light the screen or cover it: a small envelope with the
 * number of new messages sits at the top of the watch face until the
 * messages panel (swipe right) has been opened. Messages read elsewhere
 * (the phone drops their conversation) come off the count too. The texts themselves are
 * in the Messages app (messages.c); nothing is kept here.
 */

#include "notify.h"

#include <stdatomic.h>
#include <string.h>

#include "esp_log.h"
#include "lvgl.h"

#include "messages.h"
#include "vibrate.h"
#include "ui_apps.h"
#include "watch_fonts.h"

static const char *TAG = "notify";

static atomic_int s_new;     /* since the panel was last opened */
static int s_shown = -1;
static lv_obj_t *s_badge, *s_badge_text;

bool notify_post(const char *data, size_t len)
{
    const char *t1 = memchr(data, '\t', len);
    if (!t1 || !memchr(t1 + 1, '\t', data + len - t1 - 1)) {
        return false;
    }
    ESP_LOGI(TAG, "notification from %.*s", (int)(t1 - data), data);
    atomic_fetch_add(&s_new, 1);
    vibrate_short();
    return true;
}

void notify_seen(void)
{
    atomic_store(&s_new, 0);
}

static void timer_cb(lv_timer_t *t)
{
    (void)t;
    int n = atomic_load(&s_new);
    /* Never more than are still unread on the phone. */
    int unread = messages_unread();
    if (unread >= 0 && n > unread && atomic_compare_exchange_strong(&s_new, &n, unread)) {
        n = unread;
    }
    if (n == s_shown) return;
    s_shown = n;
    if (n == 0) {
        lv_obj_add_flag(s_badge, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    if (n > 1) lv_label_set_text_fmt(s_badge_text, LV_SYMBOL_ENVELOPE " %d", n);
    else lv_label_set_text(s_badge_text, LV_SYMBOL_ENVELOPE);
    lv_obj_remove_flag(s_badge, LV_OBJ_FLAG_HIDDEN);
}

void notify_ui_init(void)
{
    /* Just above the watch face (index 0), under the app list and apps. */
    s_badge = lv_obj_create(lv_screen_active());
    lv_obj_remove_style_all(s_badge);
    lv_obj_set_size(s_badge, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(s_badge, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(s_badge, lv_color_hex(0x2F6FE4), 0);
    lv_obj_set_style_radius(s_badge, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(s_badge, 2, 0);
    lv_obj_set_style_border_color(s_badge, lv_color_hex(0x0B0B10), 0);
    lv_obj_set_style_pad_hor(s_badge, 12, 0);
    lv_obj_set_style_pad_ver(s_badge, 5, 0);
    lv_obj_align(s_badge, LV_ALIGN_TOP_MID, 0, 6);
    lv_obj_remove_flag(s_badge, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_badge, LV_OBJ_FLAG_HIDDEN);
    s_badge_text = lv_label_create(s_badge);
    lv_obj_set_style_text_font(s_badge_text, &watch_font_20, 0);
    lv_obj_set_style_text_color(s_badge_text, lv_color_white(), 0);
    lv_obj_move_to_index(s_badge, 1);
    lv_timer_create(timer_cb, 500, NULL);
}
