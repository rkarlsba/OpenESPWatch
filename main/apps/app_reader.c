/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * Reader app: a text-only "browser" through the phone app (app_reader.h).
 * Start view: search (DuckDuckGo) and bookmarks. Page view: the page's
 * text in one scrolling column; the phone sends it in pieces, and the next
 * piece is fetched as you scroll towards the end. A fixed bar holds home,
 * back, links and bookmark. Swipe left leaves the app, as everywhere.
 */

#include "app_reader.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "freertos/FreeRTOS.h"

#include "i18n.h"
#include "phone_link.h"
#include "settings.h"
#include "ui_apps.h"
#include "ui_chooser.h"
#include "ui_icons.h"
#include "watch_fonts.h"

#define MAX_BOOKMARKS 8
#define DEFAULT_BOOKMARKS "NRK|https://www.nrk.no/\nWikipedia|https://no.m.wikipedia.org/\n" \
                          "Hacker News|https://news.ycombinator.com/\n"
#define LINKS_PER_LIST 8
#define TEXT_MAX 6144    /* text kept on screen; then "more" starts afresh */

/* What the phone sent last; the BLE task writes, the UI reads. */
typedef struct {
    int kind;            /* 0 none, 1 page, 2 links, 3 error */
    char head[160];
    char body[504];
} answer_t;

static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static answer_t *s_answer;          /* allocated while the app is open */
static volatile uint32_t s_answer_gen;

static lv_obj_t *s_root, *s_view, *s_status, *s_bar, *s_text, *s_more;
static bool s_loading;
static uint32_t s_loading_since;
static lv_timer_t *s_timer;
static uint32_t s_seen_gen;
static int s_page, s_pages;
static char s_title[64], s_url[96];

/* Bookmarks (NVS "bookmarks", lines "title|url") and the link list,
 * allocated only while the app is open. */
typedef struct {
    char bm_title[MAX_BOOKMARKS][40];
    char bm_url[MAX_BOOKMARKS][96];
    int nbm;
    char link_title[LINKS_PER_LIST + 1][64];
    int link_index[LINKS_PER_LIST];
    int nlinks, links_from, links_total;
    char nvs[MAX_BOOKMARKS * 140];
    answer_t view;       /* the UI's copy of the last answer */
    char text[TEXT_MAX]; /* the page text shown so far (static label text) */
    size_t text_len;
} state_t;

static state_t *S;

void reader_from_phone(const char *payload, size_t len)
{
    const char *nl = memchr(payload, '\n', len);
    if (!nl) return;
    int kind = 0;
    size_t kl = nl - payload;
    if (kl == 4 && memcmp(payload, "page", 4) == 0) kind = 1;
    else if (kl == 5 && memcmp(payload, "links", 5) == 0) kind = 2;
    else if (kl == 6 && memcmp(payload, "weberr", 6) == 0) kind = 3;
    if (!kind) return;
    const char *rest = nl + 1, *end = payload + len;
    const char *nl2 = kind == 3 ? end : memchr(rest, '\n', end - rest);
    if (!nl2) nl2 = end;
    taskENTER_CRITICAL(&s_mux);
    if (s_answer) {
        s_answer->kind = kind;
        size_t hl = nl2 - rest < sizeof(s_answer->head) - 1 ? nl2 - rest : sizeof(s_answer->head) - 1;
        memcpy(s_answer->head, rest, hl);
        s_answer->head[hl] = '\0';
        const char *b = nl2 < end ? nl2 + 1 : end;
        size_t bl = end - b < sizeof(s_answer->body) - 1 ? end - b : sizeof(s_answer->body) - 1;
        memcpy(s_answer->body, b, bl);
        s_answer->body[bl] = '\0';
        s_answer_gen++;
    }
    taskEXIT_CRITICAL(&s_mux);
}

static void load_bookmarks(void)
{
    char *buf = S->nvs;
    size_t len = sizeof(S->nvs) - 1;
    if (!settings_get_blob("bookmarks", buf, &len)) {
        strlcpy(buf, DEFAULT_BOOKMARKS, sizeof(S->nvs));
    } else {
        buf[len] = '\0';
    }
    S->nbm = 0;
    char *save = NULL;
    for (char *l = strtok_r(buf, "\n", &save); l && S->nbm < MAX_BOOKMARKS; l = strtok_r(NULL, "\n", &save)) {
        char *bar = strchr(l, '|');
        if (!bar) continue;
        *bar = '\0';
        strlcpy(S->bm_title[S->nbm], l, sizeof(S->bm_title[0]));
        strlcpy(S->bm_url[S->nbm], bar + 1, sizeof(S->bm_url[0]));
        S->nbm++;
    }
}

static void save_bookmarks(void)
{
    char *buf = S->nvs;
    int n = 0;
    for (int i = 0; i < S->nbm && n < (int)sizeof(S->nvs); i++) {
        n += snprintf(buf + n, sizeof(S->nvs) - n, "%s|%s\n", S->bm_title[i], S->bm_url[i]);
    }
    if (n > (int)sizeof(S->nvs)) n = sizeof(S->nvs);
    settings_set_blob("bookmarks", buf, n);
}

static bool request(const char *fmt, const char *arg)
{
    char req[200];
    snprintf(req, sizeof(req), fmt, arg);
    bool ok = phone_link_request(req);
    s_loading = ok;
    s_loading_since = lv_tick_get();
    lv_label_set_text(s_status, tr(ok ? S_RD_LOADING : S_MSG_NO_PHONE));
    return ok;
}

static lv_obj_t *button(lv_obj_t *parent, const char *text, lv_event_cb_t cb)
{
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_set_height(b, 48);
    lv_obj_set_flex_grow(b, 1);
    lv_obj_set_style_bg_color(b, lv_color_hex(0x2A2A2A), 0);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *l = lv_label_create(b);
    lv_label_set_text(l, text);
    lv_obj_center(l);
    return b;
}

/* ---------- Start view: search and bookmarks ---------- */

static void show_start(void);
static lv_obj_t *s_kb_box, *s_kb_ta;

static void kb_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) == LV_EVENT_READY) {
        const char *q = lv_textarea_get_text(s_kb_ta);
        if (q[0]) {
            /* Looks like an address: open it, else search. */
            bool url = strchr(q, '.') && !strchr(q, ' ');
            request(url ? "web\turl\t%s" : "web\tsearch\t%s", q);
        }
    }
    lv_obj_delete(s_kb_box);
    s_kb_box = NULL;
}

static void search_cb(lv_event_t *e)
{
    (void)e;
    s_kb_box = lv_obj_create(lv_screen_active());
    lv_obj_set_size(s_kb_box, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(s_kb_box, lv_color_black(), 0);
    lv_obj_set_style_border_width(s_kb_box, 0, 0);
    lv_obj_set_style_radius(s_kb_box, 0, 0);
    lv_obj_set_style_pad_all(s_kb_box, 14, 0);
    lv_obj_set_style_pad_top(s_kb_box, 60, 0);
    lv_obj_set_flex_flow(s_kb_box, LV_FLEX_FLOW_COLUMN);
    lv_obj_remove_flag(s_kb_box, LV_OBJ_FLAG_SCROLLABLE);
    s_kb_ta = lv_textarea_create(s_kb_box);
    lv_textarea_set_one_line(s_kb_ta, true);
    lv_textarea_set_placeholder_text(s_kb_ta, tr(S_RD_SEARCH_PH));
    lv_obj_set_width(s_kb_ta, LV_PCT(100));
    lv_obj_add_state(s_kb_ta, LV_STATE_FOCUSED);
    lv_obj_t *kb = lv_keyboard_create(s_kb_box);
    lv_obj_set_size(kb, LV_PCT(100), 220);
    lv_keyboard_set_textarea(kb, s_kb_ta);
    lv_obj_add_event_cb(kb, kb_cb, LV_EVENT_READY, NULL);
    lv_obj_add_event_cb(kb, kb_cb, LV_EVENT_CANCEL, NULL);
}

static void bookmark_cb(lv_event_t *e)
{
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    request("web\turl\t%s", S->bm_url[i]);
}

/* Long press on a bookmark removes it. */
static void bookmark_del_cb(lv_event_t *e)
{
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    memmove(&S->bm_title[i], &S->bm_title[i + 1], (S->nbm - i - 1) * sizeof(S->bm_title[0]));
    memmove(&S->bm_url[i], &S->bm_url[i + 1], (S->nbm - i - 1) * sizeof(S->bm_url[0]));
    S->nbm--;
    save_bookmarks();
    show_start();
}

static void show_start(void)
{
    lv_obj_clean(s_view);
    s_text = s_more = NULL;
    s_pages = 0;
    lv_obj_add_flag(s_bar, LV_OBJ_FLAG_HIDDEN);
    lv_obj_t *list = lv_list_create(s_view);
    lv_obj_set_size(list, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_opa(list, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(list, 0, 0);
    lv_obj_set_style_pad_row(list, 6, 0);
    lv_obj_t *b = lv_list_add_button(list, LV_SYMBOL_EDIT, tr(S_RD_SEARCH));
    lv_obj_set_style_bg_color(b, lv_color_hex(0x1C1C22), 0);
    lv_obj_set_style_text_color(b, lv_color_white(), 0);
    lv_obj_add_event_cb(b, search_cb, LV_EVENT_SHORT_CLICKED, NULL);
    for (int i = 0; i < S->nbm; i++) {
        b = lv_list_add_button(list, LV_SYMBOL_FILE, S->bm_title[i]);
        lv_obj_set_style_bg_color(b, lv_color_hex(0x1C1C22), 0);
        lv_obj_set_style_text_color(b, lv_color_white(), 0);
        lv_obj_add_event_cb(b, bookmark_cb, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)i);
        lv_obj_add_event_cb(b, bookmark_del_cb, LV_EVENT_LONG_PRESSED, (void *)(intptr_t)i);
    }
    lv_label_set_text(s_status, "");
}

/* ---------- Page view ---------- */

static void load_next(void)
{
    if ((s_loading && lv_tick_elaps(s_loading_since) < 10000) || s_page + 1 >= s_pages) return;
    char n[12];
    snprintf(n, sizeof(n), "%d", s_page + 1);
    request("web\tpage\t%s", n);
}

/* Near the end of the text: fetch the next piece. */
static void scroll_cb(lv_event_t *e)
{
    (void)e;
    if (s_text && !s_more && lv_obj_get_scroll_bottom(s_view) < lv_obj_get_height(s_view)) load_next();
}

static void more_cb(lv_event_t *e)
{
    (void)e;
    S->text_len = 0;   /* the next piece starts a fresh view */
    load_next();
}

static void back_cb(lv_event_t *e)
{
    (void)e;
    request("web\tback%s", "");
}

static void home_cb(lv_event_t *e)
{
    (void)e;
    show_start();
}

static void star_cb(lv_event_t *e)
{
    (void)e;
    if (!s_url[0] || strncmp(s_url, "http", 4) != 0) return;
    if (S->nbm == MAX_BOOKMARKS) S->nbm--;
    memmove(&S->bm_title[1], &S->bm_title[0], S->nbm * sizeof(S->bm_title[0]));
    memmove(&S->bm_url[1], &S->bm_url[0], S->nbm * sizeof(S->bm_url[0]));
    strlcpy(S->bm_title[0], s_title, sizeof(S->bm_title[0]));
    strlcpy(S->bm_url[0], s_url, sizeof(S->bm_url[0]));
    S->nbm++;
    save_bookmarks();
    lv_label_set_text(s_status, tr(S_RD_BOOKMARKED));
}

static const char *link_label(int i) { return S->link_title[i]; }

static void link_pick(int i)
{
    char n[12];
    if (i == S->nlinks) {   /* "more" */
        snprintf(n, sizeof(n), "%d", S->links_from + LINKS_PER_LIST);
        request("web\tlinks\t%s", n);
        return;
    }
    snprintf(n, sizeof(n), "%d", S->link_index[i]);
    request("web\tlink\t%s", n);
}

static void links_cb(lv_event_t *e)
{
    (void)e;
    request("web\tlinks\t%s", "0");
}

static void show_page(const char *head, const char *body)
{
    /* head: "<n>\t<pages>\t<title>\t<url>"; title and url only on piece 0 */
    char h[160];
    strlcpy(h, head, sizeof(h));
    char *f[4] = { h, NULL, NULL, NULL };
    for (int i = 1; i < 4 && f[i - 1]; i++) {
        char *t = strchr(f[i - 1], '\t');
        if (t) { *t = '\0'; f[i] = t + 1; }
    }
    int n = atoi(f[0]);
    bool append = s_text && n == s_page + 1 && S->text_len > 0;
    s_page = n;
    s_pages = f[1] ? atoi(f[1]) : 1;
    if (f[2] && f[2][0]) strlcpy(s_title, f[2], sizeof(s_title));
    if (f[3] && f[3][0]) strlcpy(s_url, f[3], sizeof(s_url));
    s_loading = false;

    size_t bl = strlen(body);
    if (append && S->text_len + 1 + bl >= TEXT_MAX) append = false;
    if (!append) {
        lv_obj_clean(s_view);
        lv_obj_remove_flag(s_bar, LV_OBJ_FLAG_HIDDEN);
        lv_obj_t *title = lv_label_create(s_view);
        lv_obj_set_width(title, LV_PCT(100));
        lv_label_set_long_mode(title, LV_LABEL_LONG_MODE_WRAP);
        lv_obj_set_style_text_font(title, &watch_font_24, 0);
        lv_obj_set_style_text_color(title, lv_color_hex(0x8AB4F8), 0);
        lv_label_set_text(title, s_title);
        s_text = lv_label_create(s_view);
        lv_obj_set_width(s_text, LV_PCT(100));
        lv_label_set_long_mode(s_text, LV_LABEL_LONG_MODE_WRAP);
        lv_obj_set_style_text_line_space(s_text, 4, 0);
        s_more = NULL;
        S->text_len = 0;
        lv_obj_scroll_to_y(s_view, 0, LV_ANIM_OFF);
    } else {
        S->text[S->text_len++] = '\n';
    }
    memcpy(S->text + S->text_len, body, bl);
    S->text_len += bl;
    S->text[S->text_len] = '\0';
    lv_label_set_text_static(s_text, S->text);

    /* Room for no more: a button to go on in a fresh view. */
    if (s_more) {
        lv_obj_delete(s_more);
        s_more = NULL;
    }
    if (s_page + 1 < s_pages && S->text_len + 600 >= TEXT_MAX) {
        s_more = button(s_view, LV_SYMBOL_DOWN, more_cb);
        lv_obj_set_flex_grow(s_more, 0);
        lv_obj_set_width(s_more, LV_PCT(100));
    }
    lv_label_set_text_fmt(s_status, "%d / %d", s_page + 1, s_pages);
    /* Keep a screenful or two ahead. */
    lv_obj_update_layout(s_view);
    if (!s_more && lv_obj_get_scroll_bottom(s_view) < lv_obj_get_height(s_view)) load_next();
}

static void show_links(const char *head, const char *body)
{
    S->links_from = atoi(head);
    const char *t = strchr(head, '\t');
    S->links_total = t ? atoi(t + 1) : 0;
    S->nlinks = 0;
    const char *p = body;
    while (*p && S->nlinks < LINKS_PER_LIST) {
        const char *e = strchr(p, '\n');
        size_t len = e ? (size_t)(e - p) : strlen(p);
        const char *tab = memchr(p, '\t', len);
        if (tab) {
            S->link_index[S->nlinks] = atoi(p);
            size_t tl = len - (tab + 1 - p);
            if (tl >= sizeof(S->link_title[0])) tl = sizeof(S->link_title[0]) - 1;
            memcpy(S->link_title[S->nlinks], tab + 1, tl);
            S->link_title[S->nlinks][tl] = '\0';
            S->nlinks++;
        }
        p = e ? e + 1 : p + len;
    }
    lv_label_set_text(s_status, "");
    if (S->nlinks == 0) {
        lv_label_set_text(s_status, tr(S_RD_NO_LINKS));
        return;
    }
    int count = S->nlinks;
    if (S->links_from + S->nlinks < S->links_total) {
        snprintf(S->link_title[S->nlinks], sizeof(S->link_title[0]), "%s", tr(S_RD_MORE));
        count++;
    }
    ui_chooser_show(tr(S_RD_LINKS), count, link_label, NULL, -1, link_pick);
}

static void tick(lv_timer_t *t)
{
    (void)t;
    if (!S || s_answer_gen == s_seen_gen) return;
    answer_t *a = &S->view;
    taskENTER_CRITICAL(&s_mux);
    s_seen_gen = s_answer_gen;
    *a = *s_answer;
    taskEXIT_CRITICAL(&s_mux);
    if (a->kind == 1) show_page(a->head, a->body);
    else if (a->kind == 2) show_links(a->head, a->body);
    else if (a->kind == 3) {
        s_loading = false;
        lv_label_set_text(s_status, a->head);
    }
}

static void reader_open(lv_obj_t *root)
{
    S = calloc(1, sizeof(*S));
    answer_t *a = calloc(1, sizeof(*a));
    if (!S || !a) {
        free(S);
        free(a);
        S = NULL;
        lv_obj_t *l = lv_label_create(root);
        lv_label_set_text(l, "No memory");
        return;
    }
    taskENTER_CRITICAL(&s_mux);
    s_answer = a;
    taskEXIT_CRITICAL(&s_mux);
    s_seen_gen = s_answer_gen;
    s_root = root;
    lv_obj_set_style_pad_hor(root, 22, 0);
    lv_obj_set_style_pad_top(root, 16, 0);
    lv_obj_set_style_pad_bottom(root, 8, 0);
    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(root, 4, 0);

    s_status = lv_label_create(root);
    lv_obj_set_width(s_status, LV_PCT(100));
    lv_obj_set_style_text_font(s_status, &watch_font_20, 0);
    lv_obj_set_style_text_color(s_status, lv_color_hex(0x9090A0), 0);
    lv_obj_set_style_text_align(s_status, LV_TEXT_ALIGN_CENTER, 0);

    s_view = lv_obj_create(root);
    lv_obj_remove_style_all(s_view);
    lv_obj_set_width(s_view, LV_PCT(100));
    lv_obj_set_flex_grow(s_view, 1);
    lv_obj_set_flex_flow(s_view, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(s_view, 8, 0);
    lv_obj_set_scroll_dir(s_view, LV_DIR_VER);
    lv_obj_add_event_cb(s_view, scroll_cb, LV_EVENT_SCROLL_END, NULL);

    s_bar = lv_obj_create(root);
    lv_obj_remove_style_all(s_bar);
    lv_obj_set_size(s_bar, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(s_bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(s_bar, 6, 0);
    button(s_bar, LV_SYMBOL_HOME, home_cb);
    button(s_bar, LV_SYMBOL_UP, back_cb);
    button(s_bar, LV_SYMBOL_LIST, links_cb);
    button(s_bar, LV_SYMBOL_PLUS, star_cb);
    s_loading = false;

    load_bookmarks();
    show_start();
    if (!phone_link_up()) {
        lv_label_set_text(s_status, tr(S_MSG_NO_PHONE));
    }
    s_timer = lv_timer_create(tick, 150, NULL);
}

static void reader_close(void)
{
    ui_chooser_close();
    if (s_kb_box) {
        lv_obj_delete(s_kb_box);
        s_kb_box = NULL;
    }
    if (s_timer) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
    taskENTER_CRITICAL(&s_mux);
    answer_t *a = s_answer;
    s_answer = NULL;
    taskEXIT_CRITICAL(&s_mux);
    free(a);
    free(S);
    S = NULL;
    s_root = s_view = s_status = s_bar = s_text = s_more = NULL;
}

const watch_app_t app_reader = {
    .name = S_APP_READER,
    .icon = ui_icon_app_reader,
    .open = reader_open,
    .close = reader_close,
};
