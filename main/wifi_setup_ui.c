/*
 * On-watch Wi-Fi setup: scan for networks, pick one from a list, type the
 * password on an on-screen keyboard. Credentials go to wifi_mgr (NVS).
 *
 * Everything here runs in the LVGL task. The screen is one full-screen
 * container with two views (list, password) that are shown/hidden, and is
 * deleted asynchronously so it is never freed inside its own event.
 */

#include "wifi_setup_ui.h"
#include "i18n.h"
#include "ui_apps.h"
#include "watch_fonts.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_log.h"

#include "wifi_mgr.h"

static const char *TAG = "wifi_setup";

#define MAX_NETS 16

static lv_obj_t *s_root = NULL;
static lv_obj_t *s_list_view, *s_list, *s_status;
static lv_obj_t *s_pw_view, *s_pw_title, *s_ta, *s_kb;
static lv_timer_t *s_poll = NULL;
static bool s_shown = false;
static char s_ssids[MAX_NETS][33];
static int s_sel = -1;
static void (*s_on_close)(void) = NULL;

static void close_setup(void)
{
    if (s_poll) {
        lv_timer_delete(s_poll);
        s_poll = NULL;
    }
    if (s_root) {
        lv_obj_delete_async(s_root);
        s_root = NULL;
    }
    if (s_on_close) {
        s_on_close();
    }
}

static void start_scan(void)
{
    lv_obj_clean(s_list);
    lv_label_set_text(s_status, tr(S_SCANNING));
    s_shown = false;
    if (wifi_mgr_scan_start() != ESP_OK) {
        lv_label_set_text(s_status, tr(S_SCAN_START_FAILED));
    }
}

static void show_password(int idx)
{
    s_sel = idx;
    char t[96];
    snprintf(t, sizeof(t), tr(S_PASSWORD_FOR), s_ssids[idx]);
    lv_label_set_text(s_pw_title, t);
    lv_textarea_set_text(s_ta, "");
    lv_obj_add_flag(s_list_view, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(s_pw_view, LV_OBJ_FLAG_HIDDEN);
}

static void save(const char *pass)
{
    if (s_sel < 0) {
        return;
    }
    esp_err_t err = wifi_mgr_set_credentials(s_ssids[s_sel], pass);
    ESP_LOGI(TAG, "saved \"%s\": %s", s_ssids[s_sel], esp_err_to_name(err));
    close_setup();
}

static void net_click_cb(lv_event_t *e)
{
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    lv_obj_t *btn = lv_event_get_target(e);
    if (lv_obj_get_state(btn) & LV_STATE_USER_1) {
        save("");   /* open network, no password */
    } else {
        show_password(idx);
    }
}

static void populate(const char *text)
{
    int n = 0;
    const char *p = text;
    while (*p && n < MAX_NETS) {
        const char *eol = strchr(p, '\n');
        if (!eol) {
            break;
        }
        int rssi = 0, open = 0, off = 0;
        if (sscanf(p, "%d\t%d\t%n", &rssi, &open, &off) >= 2 && off > 0 && p + off <= eol) {
            size_t len = eol - (p + off);
            if (len > 0 && len < sizeof(s_ssids[n])) {
                memcpy(s_ssids[n], p + off, len);
                s_ssids[n][len] = '\0';

                int bars = rssi > -60 ? 3 : rssi > -72 ? 2 : 1;
                char label[80];
                snprintf(label, sizeof(label), "%s %s%s%s%s", s_ssids[n],
                         bars == 3 ? "|||" : bars == 2 ? "||" : "|",
                         open ? " (" : "", open ? tr(S_OPEN) : "", open ? ")" : "");
                lv_obj_t *btn = lv_list_add_button(s_list, LV_SYMBOL_WIFI, label);
                lv_obj_set_height(btn, 60);
                if (open) {
                    lv_obj_add_state(btn, LV_STATE_USER_1);
                }
                lv_obj_add_event_cb(btn, net_click_cb, LV_EVENT_CLICKED, (void *)(intptr_t)n);
                n++;
            }
        }
        p = eol + 1;
    }
    lv_label_set_text(s_status, tr(n ? S_PICK_NETWORK : S_NO_NETWORKS));
}

static void poll_cb(lv_timer_t *t)
{
    (void)t;
    if (s_shown) {
        return;
    }
    static char buf[WIFI_MGR_SCAN_TEXT_MAX];
    switch (wifi_mgr_scan_result(buf, sizeof(buf))) {
    case WIFI_MGR_SCAN_DONE:
        s_shown = true;
        populate(buf);
        break;
    case WIFI_MGR_SCAN_FAILED:
        s_shown = true;
        lv_label_set_text(s_status, tr(S_SCAN_FAILED));
        break;
    default:
        break;
    }
}

static void rescan_cb(lv_event_t *e) { (void)e; start_scan(); }
static void cancel_cb(lv_event_t *e) { (void)e; close_setup(); }

static void kb_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_READY) {
        save(lv_textarea_get_text(s_ta));
    } else if (code == LV_EVENT_CANCEL) {
        lv_obj_add_flag(s_pw_view, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(s_list_view, LV_OBJ_FLAG_HIDDEN);
    }
}

static void show_pw_cb(lv_event_t *e)
{
    lv_obj_t *btn = lv_event_get_target(e);
    bool show = lv_obj_has_state(btn, LV_STATE_CHECKED);
    lv_textarea_set_password_mode(s_ta, !show);
}

static lv_obj_t *make_view(lv_obj_t *parent)
{
    lv_obj_t *v = lv_obj_create(parent);
    lv_obj_remove_style_all(v);
    lv_obj_set_size(v, LV_PCT(100), LV_PCT(100));
    lv_obj_set_flex_flow(v, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(v, 8, 0);
    lv_obj_remove_flag(v, LV_OBJ_FLAG_SCROLLABLE);
    return v;
}

static lv_obj_t *make_button(lv_obj_t *parent, const char *text, lv_event_cb_t cb)
{
    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_set_height(btn, 60);
    lv_obj_set_flex_grow(btn, 1);
    lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lbl = lv_label_create(btn);
    lv_label_set_text(lbl, text);
    lv_obj_center(lbl);
    return btn;
}

void wifi_setup_ui_close(void)
{
    if (s_root) {
        close_setup();
    }
}

bool wifi_setup_ui_is_open(void)
{
    return s_root != NULL;
}

void wifi_setup_ui_open(void (*on_close)(void))
{
    if (s_root) {
        return;
    }
    s_on_close = on_close;

    s_root = lv_obj_create(lv_screen_active());
    lv_obj_set_size(s_root, LV_PCT(100), LV_PCT(100));
    lv_obj_center(s_root);
    lv_obj_set_style_bg_color(s_root, lv_color_black(), 0);
    lv_obj_set_style_border_width(s_root, 0, 0);
    lv_obj_set_style_radius(s_root, 0, 0);
    lv_obj_set_style_pad_all(s_root, 14, 0);
    lv_obj_set_style_pad_hor(s_root, UI_PAD_HOR, 0);
    lv_obj_set_style_pad_top(s_root, UI_PAD_TOP, 0);
    lv_obj_set_style_text_font(s_root, &watch_font_24, 0);
    lv_obj_set_style_text_color(s_root, lv_color_white(), 0);
    lv_obj_remove_flag(s_root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_move_foreground(s_root);

    /* Network list view. */
    s_list_view = make_view(s_root);
    s_status = lv_label_create(s_list_view);
    s_list = lv_list_create(s_list_view);
    lv_obj_set_width(s_list, LV_PCT(100));
    lv_obj_set_flex_grow(s_list, 1);
    lv_obj_set_style_bg_color(s_list, lv_color_hex(0x101010), 0);
    lv_obj_set_style_border_color(s_list, lv_color_hex(0x404040), 0);

    lv_obj_t *row = lv_obj_create(s_list_view);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(row, 10, 0);
    make_button(row, tr(S_SEARCH_AGAIN), rescan_cb);
    make_button(row, tr(S_CANCEL), cancel_cb);

    /* Password view, hidden until a network is picked. */
    s_pw_view = make_view(s_root);
    lv_obj_add_flag(s_pw_view, LV_OBJ_FLAG_HIDDEN);
    s_pw_title = lv_label_create(s_pw_view);
    lv_label_set_long_mode(s_pw_title, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_width(s_pw_title, LV_PCT(100));

    lv_obj_t *pw_row = lv_obj_create(s_pw_view);
    lv_obj_remove_style_all(pw_row);
    lv_obj_set_size(pw_row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(pw_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(pw_row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(pw_row, 8, 0);

    s_ta = lv_textarea_create(pw_row);
    lv_textarea_set_one_line(s_ta, true);
    lv_textarea_set_password_mode(s_ta, true);
    lv_textarea_set_max_length(s_ta, 64);
    lv_textarea_set_placeholder_text(s_ta, tr(S_PASSWORD));
    lv_obj_set_flex_grow(s_ta, 1);
    lv_obj_add_state(s_ta, LV_STATE_FOCUSED);

    lv_obj_t *show = lv_button_create(pw_row);
    lv_obj_add_flag(show, LV_OBJ_FLAG_CHECKABLE);
    lv_obj_set_size(show, 64, 56);
    lv_obj_add_event_cb(show, show_pw_cb, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_t *eye = lv_label_create(show);
    lv_label_set_text(eye, LV_SYMBOL_EYE_OPEN);
    lv_obj_center(eye);

    s_kb = lv_keyboard_create(s_pw_view);
    lv_obj_set_width(s_kb, LV_PCT(100));
    lv_obj_set_flex_grow(s_kb, 1);
    lv_keyboard_set_textarea(s_kb, s_ta);
    lv_obj_add_event_cb(s_kb, kb_cb, LV_EVENT_READY, NULL);
    lv_obj_add_event_cb(s_kb, kb_cb, LV_EVENT_CANCEL, NULL);

    s_poll = lv_timer_create(poll_cb, 300, NULL);
    start_scan();
}
