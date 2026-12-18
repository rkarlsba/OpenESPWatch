/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Conversations from phone notifications; see messages.h. */

#include "messages.h"

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_log.h"

#include "phone_link.h"
#include "settings.h"

static const char *TAG = "messages";

#define DEFAULT_REPLIES "Ok 👍|Kommer snart|Kan ikke nå|Ring deg senere|Ja|Nei"

/* Allocated per conversation, newest first. */
static msg_conv_t *s_convs[MSG_MAX_CONVS];
static int s_n;
static SemaphoreHandle_t s_lock;
static atomic_uint s_gen;
static bool s_synced;     /* the phone has sent its conversation list */

static void lock(void)
{
    if (!s_lock) s_lock = xSemaphoreCreateMutex();
    xSemaphoreTake(s_lock, portMAX_DELAY);
}

static void unlock(void) { xSemaphoreGive(s_lock); }

static int find_locked(const char *id)
{
    for (int i = 0; i < s_n; i++) {
        if (strcmp(s_convs[i]->id, id) == 0) return i;
    }
    return -1;
}

static void remove_locked(int i)
{
    free(s_convs[i]);
    memmove(&s_convs[i], &s_convs[i + 1], (s_n - i - 1) * sizeof(s_convs[0]));
    s_n--;
}

/* Copy up to the next tab or newline (UTF-8 safe), advance *p past it. */
static void field(const char **p, const char *end, char *out, size_t len)
{
    const char *s = *p, *e = s;
    while (e < end && *e != '\t' && *e != '\n') e++;
    size_t k = e - s;
    if (k >= len) {
        k = len - 1;
        while (k > 0 && ((unsigned char)s[k] & 0xC0) == 0x80) k--;
    }
    memcpy(out, s, k);
    out[k] = '\0';
    *p = e < end ? e + 1 : e;
}

void messages_from_phone(const char *payload, size_t len)
{
    const char *p = payload, *end = payload + len;
    char kind[8], id[12];
    field(&p, end, kind, sizeof(kind));
    if (strcmp(kind, "convs") == 0) {
        lock();
        while (s_n) remove_locked(s_n - 1);
        s_synced = true;
        unlock();
    } else if (strcmp(kind, "convdel") == 0) {
        field(&p, end, id, sizeof(id));
        lock();
        int i = find_locked(id);
        if (i >= 0) remove_locked(i);
        unlock();
    } else if (strcmp(kind, "conv") == 0) {
        msg_conv_t *c = calloc(1, sizeof(*c));
        if (!c) return;
        char flags[8];
        field(&p, end, c->id, sizeof(c->id));
        field(&p, end, c->app, sizeof(c->app));
        field(&p, end, c->title, sizeof(c->title));
        field(&p, end, flags, sizeof(flags));
        c->can_reply = strchr(flags, 'r') != NULL;
        c->unread = strchr(flags, 'u') != NULL;
        while (p < end && c->nlines < MSG_MAX_LINES) {
            msg_line_t *l = &c->lines[c->nlines];
            char me[4];
            field(&p, end, l->sender, sizeof(l->sender));
            field(&p, end, me, sizeof(me));
            field(&p, end, l->text, sizeof(l->text));
            l->me = me[0] == '1';
            if (l->text[0] || l->sender[0]) c->nlines++;
        }
        lock();
        int i = find_locked(c->id);
        if (i >= 0) remove_locked(i);
        if (s_n == MSG_MAX_CONVS) remove_locked(s_n - 1);
        memmove(&s_convs[1], &s_convs[0], s_n * sizeof(s_convs[0]));
        s_convs[0] = c;
        s_n++;
        unlock();
        ESP_LOGI(TAG, "conversation %s (%d lines)", c->id, c->nlines);
    } else {
        return;
    }
    atomic_fetch_add(&s_gen, 1);
}

int messages_unread(void)
{
    lock();
    int n = s_synced ? 0 : -1;
    for (int i = 0; s_synced && i < s_n; i++) {
        if (!s_convs[i]->unread) continue;
        for (int k = 0; k < s_convs[i]->nlines; k++) {
            if (!s_convs[i]->lines[k].me) n++;
        }
    }
    unlock();
    return n;
}

int messages_count(void)
{
    lock();
    int n = s_n;
    unlock();
    return n;
}

bool messages_get(int idx, msg_conv_t *out)
{
    lock();
    bool ok = idx >= 0 && idx < s_n;
    if (ok) *out = *s_convs[idx];
    unlock();
    return ok;
}

int messages_find(const char *id)
{
    lock();
    int i = find_locked(id);
    unlock();
    return i;
}

uint32_t messages_generation(void)
{
    return atomic_load(&s_gen);
}

bool messages_reply(const char *id, const char *text)
{
    char req[200];
    snprintf(req, sizeof(req), "msg\treply\t%s\t%s", id, text);
    for (char *c = req + 10; *c; c++) {
        if (*c == '\n') *c = ' ';
    }
    return phone_link_request(req);
}

bool messages_mark_read(const char *id)
{
    char req[32];
    snprintf(req, sizeof(req), "msg\tread\t%s", id);
    return phone_link_request(req);
}

void messages_set_replies(const char *list)
{
    settings_set_blob("replies", list, strlen(list));
    atomic_fetch_add(&s_gen, 1);
}

int messages_replies(char out[][48], int max)
{
    char buf[200];
    size_t len = sizeof(buf) - 1;
    if (!settings_get_blob("replies", buf, &len) || len == 0) {
        strlcpy(buf, DEFAULT_REPLIES, sizeof(buf));
    } else {
        buf[len] = '\0';
    }
    int n = 0;
    char *save = NULL;
    for (char *r = strtok_r(buf, "|", &save); r && n < max; r = strtok_r(NULL, "|", &save)) {
        while (*r == ' ') r++;
        if (*r) strlcpy(out[n++], r, sizeof(out[0]));
    }
    return n;
}

/* Emoji the font lacks, mapped to FontAwesome symbols it has. */
static const struct { const char *from, *to; } s_emoji[] = {
    { "👍", "\xEF\x85\xA4" },   /* thumbs-up   U+F164 */
    { "👎", "\xEF\x85\xA5" },   /* thumbs-down U+F165 */
    { "❤️", "\xEF\x80\x84" },   /* heart       U+F004 */
    { "❤", "\xEF\x80\x84" },
    { "😀", "\xEF\x84\x98" },   /* smile       U+F118 */
    { "🙂", "\xEF\x84\x98" },
    { "😊", "\xEF\x84\x98" },
    { "😂", "\xEF\x84\x98" },
    { "😉", "\xEF\x84\x98" },
};

void messages_display_text(char *dst, size_t len, const char *src)
{
    size_t n = 0;
    while (*src && n + 1 < len) {
        bool hit = false;
        for (size_t i = 0; i < sizeof(s_emoji) / sizeof(s_emoji[0]); i++) {
            size_t fl = strlen(s_emoji[i].from), tl = strlen(s_emoji[i].to);
            if (strncmp(src, s_emoji[i].from, fl) == 0) {
                if (n + tl < len) {
                    memcpy(dst + n, s_emoji[i].to, tl);
                    n += tl;
                }
                src += fl;
                hit = true;
                break;
            }
        }
        if (!hit) dst[n++] = *src++;
    }
    dst[n] = '\0';
}
