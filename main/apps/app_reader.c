/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * Reader app: RSS/Atom feeds through the phone (app_reader.h).
 * Feeds → items (time and title) → the item as one scrolling text; the
 * phone sends text in pieces and the next is fetched as you scroll towards
 * the end. A bar holds home (feeds), back, the full article and links.
 * Swipe left leaves the app, as everywhere.
 */

#include "app_reader.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "freertos/FreeRTOS.h"

#include "i18n.h"
#include "phone_link.h"
#include "ui_apps.h"
#include "ui_chooser.h"
#include "ui_icons.h"
#include "watch_fonts.h"

#define LINKS_PER_LIST 8
#define TEXT_MAX 6144    /* text kept on screen; then "more" starts afresh */
#define FEEDS_MAX 500

enum { A_NONE, A_PAGE, A_LINKS, A_ERROR, A_FEEDS, A_ITEMS };

/* What the phone sent last; the BLE task writes, the UI reads. */
typedef struct {
    int kind;
    char head[160];
    char body[504];
} answer_t;

static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static answer_t *s_answer;          /* allocated while the app is open */
static volatile uint32_t s_answer_gen;

static lv_obj_t *s_root, *s_status, *s_list, *s_page_view, *s_bar, *s_text, *s_more, *s_items_more;
static lv_obj_t *s_btn_back, *s_btn_article, *s_btn_links;
static lv_timer_t *s_timer;
static uint32_t s_seen_gen;
static bool s_loading;
static uint32_t s_loading_since;
static int s_page, s_pages;
static int s_feed = -1;          /* feed whose items are in s_list, -1 = feed list */
static int s_items_next, s_items_total;
static int s_depth;              /* 0 = feed item, >0 = article/links followed from it */

typedef struct {
    char feeds[FEEDS_MAX + 1];   /* last "feeds" body, to go home without asking */
    char link_title[LINKS_PER_LIST + 1][64];
    int link_index[LINKS_PER_LIST];
    int nlinks, links_from, links_total;
    answer_t view;               /* the UI's copy of the last answer */
    char text[TEXT_MAX];         /* the item text shown so far (static label text) */
    size_t text_len;
} state_t;

static state_t *S;

void reader_from_phone(const char *payload, size_t len)
{
    static const struct { const char *name; int kind; } kinds[] = {
        { "page", A_PAGE }, { "links", A_LINKS }, { "weberr", A_ERROR },
        { "feeds", A_FEEDS }, { "items", A_ITEMS },
    };
    const char *nl = memchr(payload, '\n', len);
    if (!nl) return;
    int kind = A_NONE;
    size_t kl = nl - payload;
    for (size_t i = 0; i < sizeof(kinds) / sizeof(kinds[0]); i++) {
        if (strlen(kinds[i].name) == kl && memcmp(payload, kinds[i].name, kl) == 0) kind = kinds[i].kind;
    }
    if (kind == A_NONE) return;
    const char *rest = nl + 1, *end = payload + len;
    /* Errors and the feed list have no header line. */
    const char *nl2 = (kind == A_ERROR || kind == A_FEEDS) ? rest : memchr(rest, '\n', end - rest);
    if (!nl2) nl2 = end;
    taskENTER_CRITICAL(&s_mux);
    if (s_answer) {
        s_answer->kind = kind;
        size_t hl = nl2 - rest < sizeof(s_answer->head) - 1 ? nl2 - rest : sizeof(s_answer->head) - 1;
        memcpy(s_answer->head, rest, hl);
        s_answer->head[hl] = '\0';
        const char *b = kind == A_FEEDS ? rest : kind == A_ERROR ? end : (nl2 < end ? nl2 + 1 : end);
        size_t bl = end - b < sizeof(s_answer->body) - 1 ? end - b : sizeof(s_answer->body) - 1;
        memcpy(s_answer->body, b, bl);
        s_answer->body[bl] = '\0';
        if (kind == A_ERROR) {
            hl = end - rest < sizeof(s_answer->head) - 1 ? end - rest : sizeof(s_answer->head) - 1;
            memcpy(s_answer->head, rest, hl);
            s_answer->head[hl] = '\0';
        }
        s_answer_gen++;
    }
    taskEXIT_CRITICAL(&s_mux);
}

static bool request(const char *req)
{
    bool ok = phone_link_request(req);
    s_loading = ok;
    s_loading_since = lv_tick_get();
    lv_label_set_text(s_status, tr(ok ? S_RD_LOADING : S_MSG_NO_PHONE));
    return ok;
}

static bool __attribute__((format(printf, 1, 2))) requestf(const char *fmt, ...)
{
    char req[48];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(req, sizeof(req), fmt, ap);
    va_end(ap);
    return request(req);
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

static lv_obj_t *label(lv_obj_t *parent, const lv_font_t *font, uint32_t color, const char *text)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_width(l, LV_PCT(100));
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_label_set_text(l, text);
    return l;
}

static lv_obj_t *row(lv_obj_t *parent, lv_event_cb_t cb, int arg)
{
    lv_obj_t *r = lv_obj_create(parent);
    lv_obj_set_size(r, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(r, lv_color_hex(0x1C1C22), 0);
    lv_obj_set_style_border_width(r, 0, 0);
    lv_obj_set_style_radius(r, 12, 0);
    lv_obj_set_style_pad_all(r, 10, 0);
    lv_obj_set_style_pad_row(r, 2, 0);
    lv_obj_set_flex_flow(r, LV_FLEX_FLOW_COLUMN);
    lv_obj_remove_flag(r, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(r, cb, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)arg);
    return r;
}

static int field(const char **p, char sep)
{
    int v = atoi(*p);
    const char *t = strchr(*p, sep);
    *p = t ? t + 1 : *p + strlen(*p);
    return v;
}

/* ---------- Feed list and items (s_list) ---------- */

static void close_page(void)
{
    if (s_page_view) {
        lv_obj_delete(s_page_view);
        s_page_view = s_text = s_more = NULL;
    }
    s_pages = 0;
    s_depth = 0;
    lv_obj_remove_flag(s_list, LV_OBJ_FLAG_HIDDEN);
}

static void feed_cb(lv_event_t *e)
{
    requestf("feed\titems\t%d\t%d", (int)(intptr_t)lv_event_get_user_data(e), 0);
}

static void show_feeds(void)
{
    close_page();
    lv_obj_clean(s_list);
    s_items_more = NULL;
    s_feed = -1;
    lv_obj_add_flag(s_bar, LV_OBJ_FLAG_HIDDEN);
    label(s_list, &watch_font_32, 0xFFFFFF, tr(S_APP_READER));
    const char *p = S->feeds;
    while (*p) {
        const char *e = strchr(p, '\n');
        size_t len = e ? (size_t)(e - p) : strlen(p);
        const char *tab = memchr(p, '\t', len);
        if (tab) {
            char t[64];
            size_t tl = len - (tab + 1 - p);
            if (tl >= sizeof(t)) tl = sizeof(t) - 1;
            memcpy(t, tab + 1, tl);
            t[tl] = '\0';
            lv_obj_t *r = row(s_list, feed_cb, atoi(p));
            label(r, &watch_font_24, 0xE8E8F0, t);
        }
        p = e ? e + 1 : p + len;
    }
    lv_obj_scroll_to_y(s_list, 0, LV_ANIM_OFF);
}

static void item_cb(lv_event_t *e)
{
    requestf("feed\titem\t%d\t%d", s_feed, (int)(intptr_t)lv_event_get_user_data(e));
}

static void items_more_cb(lv_event_t *e)
{
    (void)e;
    requestf("feed\titems\t%d\t%d", s_feed, s_items_next);
}

static void show_items(const char *head, const char *body)
{
    /* head: "<feed>\t<from>\t<total>\t<title>" */
    const char *p = head;
    int feed = field(&p, '\t');
    int from = field(&p, '\t');
    s_items_total = field(&p, '\t');
    if (from == 0 || feed != s_feed) {
        close_page();
        lv_obj_clean(s_list);
        s_feed = feed;
        lv_obj_remove_flag(s_bar, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_btn_article, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_btn_links, LV_OBJ_FLAG_HIDDEN);
        label(s_list, &watch_font_24, 0x8AB4F8, p);
        lv_obj_scroll_to_y(s_list, 0, LV_ANIM_OFF);
    } else if (s_items_more) {
        lv_obj_delete(s_items_more);
    }
    s_items_more = NULL;
    s_items_next = from;
    for (p = body; *p;) {
        const char *e = strchr(p, '\n');
        size_t len = e ? (size_t)(e - p) : strlen(p);
        char line[128];
        if (len >= sizeof(line)) len = sizeof(line) - 1;
        memcpy(line, p, len);
        line[len] = '\0';
        char *when = strchr(line, '\t');
        char *title = when ? strchr(when + 1, '\t') : NULL;
        if (title) {
            *when++ = '\0';
            *title++ = '\0';
            int j = atoi(line);
            lv_obj_t *r = row(s_list, item_cb, j);
            if (*when) label(r, &watch_font_20, 0x9090A0, when);
            label(r, &watch_font_24, 0xE8E8F0, title);
            s_items_next = j + 1;
        }
        p = e ? e + 1 : p + len;
    }
    if (s_items_next < s_items_total) {
        s_items_more = button(s_list, tr(S_RD_MORE), items_more_cb);
        lv_obj_set_flex_grow(s_items_more, 0);
        lv_obj_set_width(s_items_more, LV_PCT(100));
    }
    lv_label_set_text(s_status, "");
}

/* ---------- Item / article text (s_page_view) ---------- */

static void load_next(void)
{
    if ((s_loading && lv_tick_elaps(s_loading_since) < 10000) || s_page + 1 >= s_pages) return;
    requestf("web\tpage\t%d", s_page + 1);
}

/* Near the end of the text: fetch the next piece. */
static void scroll_cb(lv_event_t *e)
{
    (void)e;
    if (s_text && !s_more && lv_obj_get_scroll_bottom(s_page_view) < lv_obj_get_height(s_page_view)) load_next();
}

static void more_cb(lv_event_t *e)
{
    (void)e;
    S->text_len = 0;   /* the next piece starts a fresh view */
    load_next();
}

static void home_cb(lv_event_t *e)
{
    (void)e;
    show_feeds();
}

static void back_cb(lv_event_t *e)
{
    (void)e;
    if (s_depth > 0) {
        s_depth--;
        request("web\tback");
    } else if (s_page_view) {
        close_page();
        lv_obj_remove_flag(s_bar, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_btn_article, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_btn_links, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(s_status, "");
    } else {
        show_feeds();
    }
}

static void article_cb(lv_event_t *e)
{
    (void)e;
    if (request("web\tlink\t0")) s_depth++;
}

static const char *link_label(int i) { return S->link_title[i]; }

static void link_pick(int i)
{
    if (i == S->nlinks) {   /* "more" */
        requestf("web\tlinks\t%d", S->links_from + LINKS_PER_LIST);
        return;
    }
    if (requestf("web\tlink\t%d", S->link_index[i])) s_depth++;
}

static void links_cb(lv_event_t *e)
{
    (void)e;
    request("web\tlinks\t0");
}

static void show_page(const char *head, const char *body)
{
    /* head: "<n>\t<pages>\t<title>\t<url>"; title and url only on piece 0 */
    const char *p = head;
    int n = field(&p, '\t');
    bool append = s_text && n == s_page + 1 && S->text_len > 0;
    s_page = n;
    s_pages = field(&p, '\t');
    if (s_pages < 1) s_pages = 1;
    char title[64];
    const char *t = strchr(p, '\t');
    size_t tl = t ? (size_t)(t - p) : strlen(p);
    if (tl >= sizeof(title)) tl = sizeof(title) - 1;
    memcpy(title, p, tl);
    title[tl] = '\0';
    s_loading = false;

    size_t bl = strlen(body);
    if (append && S->text_len + 1 + bl >= TEXT_MAX) append = false;
    if (!append) {
        if (s_page_view) lv_obj_delete(s_page_view);
        s_page_view = lv_obj_create(s_root);
        lv_obj_remove_style_all(s_page_view);
        lv_obj_set_width(s_page_view, LV_PCT(100));
        lv_obj_set_flex_grow(s_page_view, 1);
        lv_obj_set_flex_flow(s_page_view, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_row(s_page_view, 8, 0);
        lv_obj_set_scroll_dir(s_page_view, LV_DIR_VER);
        lv_obj_add_event_cb(s_page_view, scroll_cb, LV_EVENT_SCROLL_END, NULL);
        lv_obj_move_to_index(s_page_view, 1);   /* between status and bar */
        lv_obj_add_flag(s_list, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(s_bar, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(s_btn_article, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(s_btn_links, LV_OBJ_FLAG_HIDDEN);
        if (title[0]) label(s_page_view, &watch_font_24, 0x8AB4F8, title);
        s_text = label(s_page_view, &watch_font_24, 0xE8E8F0, "");
        lv_obj_set_style_text_line_space(s_text, 4, 0);
        s_more = NULL;
        S->text_len = 0;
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
        s_more = button(s_page_view, LV_SYMBOL_DOWN, more_cb);
        lv_obj_set_flex_grow(s_more, 0);
        lv_obj_set_width(s_more, LV_PCT(100));
    }
    lv_label_set_text(s_status, "");
    /* Keep a screenful or two ahead. */
    lv_obj_update_layout(s_page_view);
    if (!s_more && lv_obj_get_scroll_bottom(s_page_view) < lv_obj_get_height(s_page_view)) load_next();
}

static void show_links(const char *head, const char *body)
{
    const char *p = head;
    S->links_from = field(&p, '\t');
    S->links_total = field(&p, '\t');
    S->nlinks = 0;
    for (p = body; *p && S->nlinks < LINKS_PER_LIST;) {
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
    if (S->nlinks == 0) {
        lv_label_set_text(s_status, tr(S_RD_NO_LINKS));
        return;
    }
    lv_label_set_text(s_status, "");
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
    s_loading = false;
    switch (a->kind) {
    case A_PAGE: show_page(a->head, a->body); break;
    case A_LINKS: show_links(a->head, a->body); break;
    case A_ITEMS: show_items(a->head, a->body); break;
    case A_FEEDS:
        strlcpy(S->feeds, a->body, sizeof(S->feeds));
        lv_label_set_text(s_status, "");
        if (s_feed < 0 && !s_page_view) show_feeds();
        break;
    case A_ERROR: lv_label_set_text(s_status, a->head); break;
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
    s_feed = -1;
    s_depth = 0;
    s_loading = false;
    lv_obj_set_style_pad_hor(root, UI_PAD_HOR, 0);
    lv_obj_set_style_pad_top(root, UI_APP_TOP, 0);
    lv_obj_set_style_pad_bottom(root, UI_PAD_BOTTOM, 0);
    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(root, 4, 0);
    lv_obj_remove_flag(root, LV_OBJ_FLAG_SCROLLABLE);

    s_status = lv_label_create(root);
    lv_obj_set_width(s_status, LV_PCT(100));
    lv_obj_set_style_text_font(s_status, &watch_font_20, 0);
    lv_obj_set_style_text_color(s_status, lv_color_hex(0x9090A0), 0);
    lv_obj_set_style_text_align(s_status, LV_TEXT_ALIGN_CENTER, 0);

    s_list = lv_obj_create(root);
    lv_obj_remove_style_all(s_list);
    lv_obj_set_width(s_list, LV_PCT(100));
    lv_obj_set_flex_grow(s_list, 1);
    lv_obj_set_flex_flow(s_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(s_list, 8, 0);
    lv_obj_set_scroll_dir(s_list, LV_DIR_VER);

    s_bar = lv_obj_create(root);
    lv_obj_remove_style_all(s_bar);
    lv_obj_set_size(s_bar, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(s_bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(s_bar, 6, 0);
    button(s_bar, LV_SYMBOL_HOME, home_cb);
    s_btn_back = button(s_bar, LV_SYMBOL_LEFT, back_cb);
    s_btn_article = button(s_bar, LV_SYMBOL_FILE, article_cb);
    s_btn_links = button(s_bar, LV_SYMBOL_LIST, links_cb);

    show_feeds();
    if (!phone_link_up()) lv_label_set_text(s_status, tr(S_MSG_NO_PHONE));
    else request("feed\tlist");
    s_timer = lv_timer_create(tick, 150, NULL);
}

static void reader_close(void)
{
    ui_chooser_close();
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
    s_root = s_status = s_list = s_page_view = s_bar = s_text = s_more = s_items_more = NULL;
    s_btn_back = s_btn_article = s_btn_links = NULL;
}

const watch_app_t app_reader = {
    .name = S_APP_READER,
    .icon = ui_icon_app_reader,
    .open = reader_open,
    .close = reader_close,
};
