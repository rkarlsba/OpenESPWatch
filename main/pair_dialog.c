/*
 * Pairing prompt: a simple Yes/No dialog shown on the watch when a peer
 * tries to pair. Wakes the screen first so the user can actually answer.
 */

#include "pair_dialog.h"
#include "i18n.h"
#include "watch_fonts.h"

#include <stdlib.h>
#include <string.h>

#include "esp_log.h"
#include "lvgl.h"
#include "bsp/esp-bsp.h"

#include "screen_power.h"

static const char *TAG = "pair_dialog";

typedef struct {
    void (*cb)(bool accept, void *arg);
    void *arg;
    lv_obj_t *mbox;
} pair_ctx_t;

static pair_ctx_t *s_ctx = NULL;
static lv_timer_t *s_timeout;

#define ANSWER_MS 30000   /* no answer: reject, so the prompt never sticks */

static void answer(bool accept)
{
    pair_ctx_t *ctx = s_ctx;
    if (s_timeout) {
        lv_timer_delete(s_timeout);
        s_timeout = NULL;
    }
    screen_power_hold(false);
    if (ctx) {
        if (ctx->mbox) {
            lv_msgbox_close_async(ctx->mbox);
        }
        void (*cb)(bool, void *) = ctx->cb;
        void *arg = ctx->arg;
        s_ctx = NULL;
        free(ctx);
        if (cb) {
            cb(accept, arg);
        }
    }
}

static void timeout_cb(lv_timer_t *t)
{
    (void)t;
    ESP_LOGI(TAG, "no answer, rejected");
    s_timeout = NULL;   /* one-shot: deleted by LVGL after this call */
    answer(false);
}

void pair_dialog_cancel(void)
{
    if (s_ctx) answer(false);
}

static void yes_cb(lv_event_t *e) { (void)e; answer(true); }
static void no_cb(lv_event_t *e)  { (void)e; answer(false); }

static void show_locked(const char *peer)
{
    lv_obj_t *scr = lv_screen_active();
    const char *btns[] = {tr(S_YES), tr(S_NO)};
    char txt[96];
    snprintf(txt, sizeof(txt), tr(S_PAIR_QUESTION), peer);

    lv_obj_t *mbox = lv_msgbox_create(scr);
    lv_msgbox_add_title(mbox, "Bluetooth");
    lv_msgbox_add_text(mbox, txt);
    lv_obj_t *b1 = lv_msgbox_add_footer_button(mbox, btns[0]);
    lv_obj_t *b2 = lv_msgbox_add_footer_button(mbox, btns[1]);
    lv_obj_add_event_cb(b1, yes_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(b2, no_cb,  LV_EVENT_CLICKED, NULL);
    lv_obj_center(mbox);

    lv_obj_set_width(mbox, 360);
    lv_obj_set_style_text_font(mbox, &watch_font_24, 0);
    lv_obj_set_style_pad_all(mbox, 18, 0);

    lv_obj_t *footer = lv_msgbox_get_footer(mbox);
    if (footer) {
        uint32_t n = lv_obj_get_child_count(footer);
        for (uint32_t i = 0; i < n; i++) {
            lv_obj_t *btn = lv_obj_get_child(footer, i);
            lv_obj_set_height(btn, 64);
            lv_obj_set_flex_grow(btn, 1);
            lv_obj_set_style_text_font(btn, &watch_font_24, 0);
        }
    }

    s_ctx->mbox = mbox;
    if (s_timeout) lv_timer_delete(s_timeout);
    s_timeout = lv_timer_create(timeout_cb, ANSWER_MS, NULL);
    screen_power_hold(true);   /* lit until answered or timed out */
    lv_timer_set_repeat_count(s_timeout, 1);
    ESP_LOGI(TAG, "prompt shown for %s", peer);
}

void pair_dialog_show(const char *peer_name,
                      void (*on_answer)(bool accept, void *arg),
                      void *arg)
{
    /* Wake the screen so the user can answer. */
    screen_power_wake(SCREEN_WHY_PAIRING);

    if (!bsp_display_lock(0)) {
        ESP_LOGE(TAG, "no display lock; rejecting");
        if (on_answer) on_answer(false, arg);
        return;
    }
    if (s_ctx) {
        /* A newer request replaces an unanswered one. */
        if (s_ctx->mbox) {
            lv_msgbox_close(s_ctx->mbox);
        }
        free(s_ctx);
        s_ctx = NULL;
    }
    s_ctx = calloc(1, sizeof(*s_ctx));
    if (!s_ctx) {
        bsp_display_unlock();
        if (on_answer) on_answer(false, arg);
        return;
    }
    s_ctx->cb = on_answer;
    s_ctx->arg = arg;
    show_locked(peer_name ? peer_name : tr(S_UNKNOWN_DEVICE));
    bsp_display_unlock();
}
