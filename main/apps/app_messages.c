/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * Messages app: conversations from phone notifications (messages.h),
 * newest first. Tap one to read it; reply with a canned answer or the
 * keyboard, or mark it read. Replies go out through the phone app, using
 * the reply button of the notification on the phone (as Wear OS does).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "face.h"
#include "i18n.h"
#include "messages.h"
#include "notify.h"
#include "phone_link.h"
#include "ui_apps.h"
#include "ui_chooser.h"
#include "ui_icons.h"
#include "watch_fonts.h"

#define MAX_REPLIES 8

typedef struct {
    msg_conv_t conv;              /* the open conversation */
    char replies[MAX_REPLIES + 1][48];
    char shown[MAX_REPLIES + 1][56];
    int nreplies;
    char text[160];
} state_t;

static state_t *S;
static lv_obj_t *s_root, *s_status, *s_kb_box, *s_kb_ta;
static lv_timer_t *s_timer;
static uint32_t s_gen;
static char s_open_id[12];        /* "" = list view */

static void show(void);

/* Colours from the chosen dial colour (the classic face's palette), so the
 * app looks like the rest of the watch rather than grey boxes on black. */
static struct {
    lv_color_t bg, top, card, in, me, button, accent, text, muted;
} T;

#define BUBBLE_MAX_W 268   /* label width; the bubble adds its padding */

static void theme_load(void)
{
    uint32_t bg, tick, hand;
    face_palette_classic(&bg, &tick, &hand);
    lv_color_t b = lv_color_hex(bg), t = lv_color_hex(tick);
    T.bg = b;
    T.top = lv_color_mix(t, b, 30);   /* the page */
    T.card = lv_color_mix(t, b, 54);
    T.in = lv_color_mix(t, b, 62);
    T.me = lv_color_mix(t, b, 100);
    T.button = lv_color_mix(t, b, 84);
    T.accent = t;
    T.text = lv_color_hex(hand);
    T.muted = lv_color_mix(t, b, 160);
}

static lv_obj_t *label(lv_obj_t *parent, const lv_font_t *font, lv_color_t color, const char *text)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_width(l, LV_PCT(100));
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, color, 0);
    messages_display_text(S->text, sizeof(S->text), text);
    lv_label_set_text(l, S->text);
    return l;
}

/* A rounded box that fits its text, on the left (incoming) or right. */
static lv_obj_t *bubble(lv_obj_t *parent, bool me, const char *text)
{
    lv_obj_t *row = lv_obj_create(parent);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, me ? LV_FLEX_ALIGN_END : LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *b = lv_obj_create(row);
    lv_obj_remove_style_all(b);
    lv_obj_set_size(b, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(b, me ? T.me : T.in, 0);
    lv_obj_set_style_radius(b, 20, 0);
    lv_obj_set_style_pad_hor(b, 14, 0);
    lv_obj_set_style_pad_ver(b, 8, 0);
    lv_obj_remove_flag(b, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *l = label(b, &watch_font_24, T.text, text);
    lv_obj_set_width(l, LV_SIZE_CONTENT);
    lv_obj_set_style_max_width(l, BUBBLE_MAX_W, 0);
    return b;
}

static void status(i18n_str_t s)
{
    if (s_status) lv_label_set_text(s_status, tr(s));
}

static void send(const char *text)
{
    status(messages_reply(s_open_id, text) ? S_MSG_SENT : S_MSG_NO_PHONE);
}

static void kb_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) == LV_EVENT_READY && lv_textarea_get_text(s_kb_ta)[0]) {
        send(lv_textarea_get_text(s_kb_ta));
    }
    lv_obj_delete(s_kb_box);
    s_kb_box = s_kb_ta = NULL;
}

static void open_keyboard(void)
{
    s_kb_box = lv_obj_create(lv_screen_active());
    lv_obj_set_size(s_kb_box, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(s_kb_box, T.bg, 0);
    lv_obj_set_style_border_width(s_kb_box, 0, 0);
    lv_obj_set_style_radius(s_kb_box, 0, 0);
    lv_obj_set_style_pad_all(s_kb_box, 14, 0);
    lv_obj_set_style_pad_top(s_kb_box, 40, 0);
    lv_obj_set_flex_flow(s_kb_box, LV_FLEX_FLOW_COLUMN);
    lv_obj_remove_flag(s_kb_box, LV_OBJ_FLAG_SCROLLABLE);
    s_kb_ta = lv_textarea_create(s_kb_box);
    lv_textarea_set_max_length(s_kb_ta, 150);
    lv_obj_set_width(s_kb_ta, LV_PCT(100));
    lv_obj_set_flex_grow(s_kb_ta, 1);
    lv_obj_add_state(s_kb_ta, LV_STATE_FOCUSED);
    lv_obj_t *kb = lv_keyboard_create(s_kb_box);
    lv_obj_set_size(kb, LV_PCT(100), 220);
    lv_keyboard_set_textarea(kb, s_kb_ta);
    lv_obj_add_event_cb(kb, kb_cb, LV_EVENT_READY, NULL);
    lv_obj_add_event_cb(kb, kb_cb, LV_EVENT_CANCEL, NULL);
}

static const char *reply_label(int i) { return S->shown[i]; }

static void reply_pick(int i)
{
    if (i == S->nreplies) {
        open_keyboard();
    } else {
        send(S->replies[i]);
    }
}

static void reply_cb(lv_event_t *e)
{
    (void)e;
    S->nreplies = messages_replies(S->replies, MAX_REPLIES);
    for (int i = 0; i < S->nreplies; i++) {
        messages_display_text(S->shown[i], sizeof(S->shown[i]), S->replies[i]);
    }
    snprintf(S->shown[S->nreplies], sizeof(S->shown[0]), "%s %s", LV_SYMBOL_KEYBOARD, tr(S_MSG_TYPE));
    ui_chooser_show(tr(S_MSG_REPLY), S->nreplies + 1, reply_label, NULL, -1, reply_pick);
}

static void read_cb(lv_event_t *e)
{
    (void)e;
    if (messages_mark_read(s_open_id)) {
        s_open_id[0] = '\0';   /* back to the list; the phone drops it */
        show();
    } else {
        status(S_MSG_NO_PHONE);
    }
}

static void list_back_cb(lv_event_t *e)
{
    (void)e;
    s_open_id[0] = '\0';
    show();
}

static void conv_click_cb(lv_event_t *e)
{
    msg_conv_t c;
    if (messages_get((int)(intptr_t)lv_event_get_user_data(e), &c)) {
        strlcpy(s_open_id, c.id, sizeof(s_open_id));
        show();
    }
}

static lv_obj_t *button(lv_obj_t *parent, const char *text, lv_event_cb_t cb)
{
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_set_height(b, 52);
    lv_obj_set_flex_grow(b, 1);
    lv_obj_set_style_bg_color(b, T.button, 0);
    lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *l = lv_label_create(b);
    lv_obj_set_style_text_font(l, &watch_font_20, 0);
    lv_obj_set_style_text_color(l, T.text, 0);
    lv_label_set_text(l, text);
    lv_obj_center(l);
    return b;
}

static void show_conv(void)
{
    msg_conv_t *c = &S->conv;
    int i = messages_find(s_open_id);
    if (i < 0 || !messages_get(i, c)) {
        s_open_id[0] = '\0';   /* read on the phone meanwhile */
        show();
        return;
    }
    char head[80];
    snprintf(head, sizeof(head), LV_SYMBOL_LEFT " %s", c->title);
    lv_obj_t *t = label(s_root, &watch_font_32, T.text, head);
    lv_label_set_long_mode(t, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_add_flag(t, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(t, list_back_cb, LV_EVENT_CLICKED, NULL);
    for (int k = 0; k < c->nlines; k++) {
        const msg_line_t *l = &c->lines[k];
        if (!l->me && l->sender[0] && strcmp(l->sender, c->title) != 0) {
            lv_obj_t *n = label(s_root, &watch_font_20, T.accent, l->sender);
            lv_obj_set_style_pad_left(n, 14, 0);
        }
        bubble(s_root, l->me, l->text);
    }
    lv_obj_t *bar = lv_obj_create(s_root);
    lv_obj_remove_style_all(bar);
    lv_obj_set_size(bar, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(bar, 8, 0);
    lv_obj_set_style_pad_top(bar, 6, 0);
    if (c->can_reply) button(bar, tr(S_MSG_REPLY), reply_cb);
    button(bar, tr(S_MSG_MARK_READ), read_cb);
    s_status = label(s_root, &watch_font_20, T.muted, "");
    lv_obj_set_style_text_align(s_status, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_scroll_to_view(bar, LV_ANIM_OFF);
}

static void show_list(void)
{
    label(s_root, &watch_font_32, T.text, tr(S_APP_MESSAGES));
    int n = messages_count();
    if (n == 0) {
        label(s_root, &watch_font_24, T.muted, tr(S_MSG_NONE));
        return;
    }
    msg_conv_t *c = &S->conv;
    for (int i = 0; i < n && messages_get(i, c); i++) {
        lv_obj_t *row = lv_obj_create(s_root);
        lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
        lv_obj_set_style_bg_color(row, T.card, 0);
        lv_obj_set_style_border_width(row, 0, 0);
        lv_obj_set_style_shadow_width(row, 0, 0);
        lv_obj_set_style_radius(row, 22, 0);
        lv_obj_set_style_pad_hor(row, 16, 0);
        lv_obj_set_style_pad_ver(row, 10, 0);
        lv_obj_set_style_pad_row(row, 2, 0);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_COLUMN);
        lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_event_cb(row, conv_click_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        char head[64];
        snprintf(head, sizeof(head), "%s%s", c->unread ? "• " : "", c->title);
        lv_obj_t *h = label(row, &watch_font_24, c->unread ? T.accent : T.text, head);
        lv_label_set_long_mode(h, LV_LABEL_LONG_MODE_DOTS);
        if (c->nlines) {
            lv_obj_t *p = label(row, &watch_font_20, T.muted, c->lines[c->nlines - 1].text);
            lv_label_set_long_mode(p, LV_LABEL_LONG_MODE_DOTS);
        }
    }
}

static void show(void)
{
    ui_chooser_close();
    lv_obj_clean(s_root);
    s_status = NULL;
    if (s_open_id[0]) show_conv();
    else show_list();
}

static void tick(lv_timer_t *t)
{
    (void)t;
    uint32_t g = messages_generation();
    if (g != s_gen && !s_kb_box && !ui_chooser_is_open()) {
        s_gen = g;
        show();
    }
}

static void msg_open(lv_obj_t *root)
{
    notify_seen();
    S = calloc(1, sizeof(*S));
    s_root = root;
    theme_load();
    /* Solid: a gradient shows bands in 16-bit colour. */
    lv_obj_set_style_bg_color(root, T.top, 0);
    lv_obj_set_style_text_color(root, T.text, 0);
    lv_obj_add_flag(root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(root, LV_DIR_VER);
    lv_obj_set_style_pad_hor(root, UI_PAD_HOR, 0);
    lv_obj_set_style_pad_top(root, UI_APP_TOP, 0);
    lv_obj_set_style_pad_bottom(root, UI_PAD_BOTTOM, 0);
    lv_obj_set_style_pad_row(root, 10, 0);
    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
    if (!S) return;
    s_open_id[0] = '\0';
    s_gen = messages_generation();
    show();
    s_timer = lv_timer_create(tick, 400, NULL);
}

static void msg_close(void)
{
    notify_seen();
    ui_chooser_close();
    if (s_kb_box) {
        lv_obj_delete(s_kb_box);
        s_kb_box = s_kb_ta = NULL;
    }
    if (s_timer) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
    free(S);
    S = NULL;
    s_root = s_status = NULL;
}

const watch_app_t app_messages = {
    .name = S_APP_MESSAGES,
    .icon = ui_icon_app_messages,
    .open = msg_open,
    .close = msg_close,
};
