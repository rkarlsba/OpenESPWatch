/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * Weather over Wi-Fi: when the watch is on a network, it fetches the MET
 * Norway forecast (api.met.no, the data behind yr.no) itself, so it stays
 * current without the phone.
 *
 * Position: the last one the phone sent ("loc=" in the forecast), else a
 * rough IP-based lookup (ip-api.com). MET's answer is ~36 KB of JSON; it is
 * parsed as a stream with a tiny tokenizer that keeps only what we show,
 * then summarised the same way the phone app does and stored through
 * weather_set(), so the rest of the firmware can't tell the difference.
 */

#include "wx_fetch.h"

#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"

#include "build_info.h"
#include "weather.h"

static const char *TAG = "wx_fetch";

#define USER_AGENT     WATCH_NAME "/" WATCH_VERSION " https://github.com/rkarlsba/privat"
#define MIN_AGE_S      (30 * 60)   /* MET: don't repeat requests within 30 min */
#define MAX_ENTRIES    96
#define STACK_DEPTH    12

typedef struct {
    time_t t;
    float temp, wind, p1, p6;
    bool has_p1, has_p6;
    char sym1[28], sym6[28];
} entry_t;

static atomic_bool s_busy = false;

/* ---------- Streaming JSON tokenizer (just enough for MET) ---------- */

typedef struct {
    char type;           /* 'o' object, 'a' array */
    char name[24];       /* key that opened it, "" in arrays */
} frame_t;

typedef struct {
    frame_t stack[STACK_DEPTH];
    int depth;
    bool in_str, esc, expect_key;
    char tok[40];
    int tlen;
    bool in_lit;
    char key[24];
    entry_t *entries;
    int n;               /* entries filled; current is n-1 */
} parser_t;

static const char *frame_name(parser_t *p, int up)
{
    int i = p->depth - 1 - up;
    return i >= 0 && i < STACK_DEPTH ? p->stack[i].name : "";
}

/* Days since 1970-01-01 for a civil date (Howard Hinnant). */
static long days_from_civil(int y, int m, int d)
{
    y -= m <= 2;
    long era = (y >= 0 ? y : y - 399) / 400;
    unsigned yoe = (unsigned)(y - era * 400);
    unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (long)doe - 719468;
}

static void value(parser_t *p, const char *v)
{
    const char *top = frame_name(p, 0), *parent = frame_name(p, 1);
    if (strcmp(p->key, "time") == 0 && strcmp(parent, "timeseries") == 0) {
        if (p->n >= MAX_ENTRIES) return;
        entry_t *e = &p->entries[p->n++];
        memset(e, 0, sizeof(*e));
        int Y, M, D, h, mi, s;
        if (sscanf(v, "%d-%d-%dT%d:%d:%d", &Y, &M, &D, &h, &mi, &s) == 6) {
            e->t = (time_t)days_from_civil(Y, M, D) * 86400 + h * 3600 + mi * 60 + s;
        }
        return;
    }
    if (p->n == 0) return;
    entry_t *e = &p->entries[p->n - 1];
    bool n1 = strcmp(parent, "next_1_hours") == 0, n6 = strcmp(parent, "next_6_hours") == 0;
    if (strcmp(top, "details") == 0 && strcmp(parent, "instant") == 0) {
        if (strcmp(p->key, "air_temperature") == 0) e->temp = strtof(v, NULL);
        else if (strcmp(p->key, "wind_speed") == 0) e->wind = strtof(v, NULL);
    } else if (strcmp(top, "summary") == 0 && strcmp(p->key, "symbol_code") == 0) {
        if (n1) strlcpy(e->sym1, v, sizeof(e->sym1));
        else if (n6) strlcpy(e->sym6, v, sizeof(e->sym6));
    } else if (strcmp(top, "details") == 0 && strcmp(p->key, "precipitation_amount") == 0) {
        if (n1) { e->p1 = strtof(v, NULL); e->has_p1 = true; }
        else if (n6) { e->p6 = strtof(v, NULL); e->has_p6 = true; }
    }
}

static void push(parser_t *p, char type)
{
    if (p->depth < STACK_DEPTH) {
        frame_t *f = &p->stack[p->depth];
        f->type = type;
        bool in_obj = p->depth > 0 && p->stack[p->depth - 1].type == 'o';
        strlcpy(f->name, in_obj ? p->key : "", sizeof(f->name));
    }
    p->depth++;
    p->expect_key = type == 'o';
}

static void end_literal(parser_t *p)
{
    if (p->in_lit) {
        p->tok[p->tlen] = '\0';
        value(p, p->tok);
        p->in_lit = false;
        p->tlen = 0;
    }
}

static void feed(parser_t *p, const char *buf, int len)
{
    for (int i = 0; i < len; i++) {
        char c = buf[i];
        if (p->in_str) {
            if (p->esc) { p->esc = false; continue; }
            if (c == '\\') { p->esc = true; continue; }
            if (c == '"') {
                p->in_str = false;
                p->tok[p->tlen] = '\0';
                bool in_obj = p->depth > 0 && p->depth <= STACK_DEPTH && p->stack[p->depth - 1].type == 'o';
                if (in_obj && p->expect_key) strlcpy(p->key, p->tok, sizeof(p->key));
                else value(p, p->tok);
                p->tlen = 0;
                continue;
            }
            if (p->tlen < (int)sizeof(p->tok) - 1) p->tok[p->tlen++] = c;
            continue;
        }
        switch (c) {
        case '"': end_literal(p); p->in_str = true; p->tlen = 0; break;
        case '{': end_literal(p); push(p, 'o'); break;
        case '[': end_literal(p); push(p, 'a'); break;
        case '}': case ']': end_literal(p); if (p->depth > 0) p->depth--; p->expect_key = false; break;
        case ':': end_literal(p); p->expect_key = false; break;
        case ',':
            end_literal(p);
            p->expect_key = p->depth > 0 && p->depth <= STACK_DEPTH && p->stack[p->depth - 1].type == 'o';
            break;
        case ' ': case '\n': case '\r': case '\t': end_literal(p); break;
        default:
            p->in_lit = true;
            if (p->tlen < (int)sizeof(p->tok) - 1) p->tok[p->tlen++] = c;
            break;
        }
    }
}

/* ---------- HTTP ---------- */

typedef void (*sink_fn)(void *ctx, const char *buf, int len);

static esp_err_t http_get(const char *url, sink_fn sink, void *ctx)
{
    esp_http_client_config_t cfg = {
        .url = url,
        .user_agent = USER_AGENT,
        .timeout_ms = 15000,
        .buffer_size = 2048,
        .crt_bundle_attach = esp_crt_bundle_attach,
    };
    esp_http_client_handle_t c = esp_http_client_init(&cfg);
    if (!c) return ESP_FAIL;
    esp_err_t err = esp_http_client_open(c, 0);
    if (err == ESP_OK) {
        esp_http_client_fetch_headers(c);
        int status = esp_http_client_get_status_code(c);
        if (status != 200) {
            ESP_LOGW(TAG, "%s -> HTTP %d", url, status);
            err = ESP_FAIL;
        } else {
            char *buf = malloc(1024);
            int n;
            while (buf && (n = esp_http_client_read(c, buf, 1024)) > 0) {
                sink(ctx, buf, n);
            }
            free(buf);
        }
    }
    esp_http_client_cleanup(c);
    return err;
}

typedef struct { char buf[256]; int n; } small_t;

static void small_sink(void *ctx, const char *buf, int len)
{
    small_t *s = ctx;
    int k = len < (int)sizeof(s->buf) - 1 - s->n ? len : (int)sizeof(s->buf) - 1 - s->n;
    memcpy(s->buf + s->n, buf, k);
    s->n += k;
    s->buf[s->n] = '\0';
}

static void parser_sink(void *ctx, const char *buf, int len)
{
    feed(ctx, buf, len);
}

/* Rough position from the public IP address. */
static bool ip_location(float *lat, float *lon, char *city, size_t len)
{
    small_t s = { .n = 0 };
    if (http_get("http://ip-api.com/json/?fields=status,lat,lon,city", small_sink, &s) != ESP_OK) {
        return false;
    }
    char *a = strstr(s.buf, "\"lat\":"), *o = strstr(s.buf, "\"lon\":"), *c = strstr(s.buf, "\"city\":\"");
    if (!strstr(s.buf, "success") || !a || !o) {
        return false;
    }
    *lat = strtof(a + 6, NULL);
    *lon = strtof(o + 6, NULL);
    city[0] = '\0';
    if (c) {
        c += 8;
        char *end = strchr(c, '"');
        size_t k = end ? (size_t)(end - c) : 0;
        if (k >= len) k = len - 1;
        memcpy(city, c, k);
        city[k] = '\0';
    }
    return true;
}

/* ---------- Summary, same rules as the phone app (Weather.kt) ---------- */

static int x10(float v) { return (int)lroundf(v * 10); }

static int local_yday(time_t t, int *year, int *hour)
{
    struct tm tm;
    localtime_r(&t, &tm);
    if (year) *year = tm.tm_year;
    if (hour) *hour = tm.tm_hour;
    return tm.tm_yday;
}

static void build_and_store(const entry_t *e, int n, const char *place, float lat, float lon)
{
    char out[512];
    int len = 0;
#define ADD(...) do { if (len < (int)sizeof(out)) len += snprintf(out + len, sizeof(out) - len, __VA_ARGS__); } while (0)
    const entry_t *now = &e[0];
    ADD("place=%.30s\nloc=%.4f|%.4f\nupdated=%lld\n", place, lat, lon, (long long)time(NULL));
    ADD("now=%d|%s|%d|%d\n", x10(now->temp), now->sym1[0] ? now->sym1 : now->sym6[0] ? now->sym6 : "cloudy",
        x10(now->wind), x10(now->has_p1 ? now->p1 : 0));

    int hours = 0, k = 0;
    for (int i = 1; i < n && hours < WX_MAX_HOURS; i++) {
        if (!e[i].sym1[0]) continue;
        if (k++ % 2 == 1) {
            ADD("h=%lld|%d|%s|%d\n", (long long)e[i].t, x10(e[i].temp), e[i].sym1, x10(e[i].p1));
            hours++;
        }
    }

    int days = 0;
    for (int i = 0; i < n && days < WX_MAX_DAYS;) {
        int y0, yd = local_yday(e[i].t, &y0, NULL);
        float mn = 1e9, mx = -1e9, p6 = 0, p1 = 0;
        bool six = false;
        const char *sym = NULL;
        int best = 99, j = i;
        for (; j < n; j++) {
            int y, h, d = local_yday(e[j].t, &y, &h);
            if (d != yd || y != y0) break;
            if (e[j].temp < mn) mn = e[j].temp;
            if (e[j].temp > mx) mx = e[j].temp;
            if (e[j].has_p6 && h % 6 == 0) { p6 += e[j].p6; six = true; }
            if (e[j].has_p1) p1 += e[j].p1;
            int dist = abs(h - 12);
            const char *s = e[j].sym6[0] ? e[j].sym6 : e[j].sym1[0] ? e[j].sym1 : NULL;
            if (s && dist < best) { best = dist; sym = s; }
        }
        struct tm tm;
        localtime_r(&e[i].t, &tm);
        tm.tm_hour = tm.tm_min = tm.tm_sec = 0;
        ADD("d=%lld|%d|%d|%s|%d\n", (long long)mktime(&tm), x10(mn), x10(mx), sym ? sym : "cloudy",
            x10(six ? p6 : p1));
        days++;
        i = j;
    }
#undef ADD
    /* Drop the last (partial) line if it overflowed. */
    if (len >= (int)sizeof(out)) {
        len = sizeof(out) - 1;
        while (len > 0 && out[len - 1] != '\n') len--;
    }
    weather_set(out, len);
}

/* ---------- Task ---------- */

static void fetch_task(void *arg)
{
    (void)arg;
    float lat, lon;
    char place[40] = "";
    if (!weather_location(&lat, &lon, place, sizeof(place))) {
        if (!ip_location(&lat, &lon, place, sizeof(place))) {
            ESP_LOGW(TAG, "no position (phone never sent one, IP lookup failed)");
            goto done;
        }
        ESP_LOGI(TAG, "IP position %.2f, %.2f (%s)", lat, lon, place);
    }

    parser_t *p = calloc(1, sizeof(*p));
    entry_t *entries = calloc(MAX_ENTRIES, sizeof(entry_t));
    if (!p || !entries) {
        free(p);
        free(entries);
        goto done;
    }
    p->entries = entries;
    char url[128];
    snprintf(url, sizeof(url),
             "https://api.met.no/weatherapi/locationforecast/2.0/compact?lat=%.4f&lon=%.4f", lat, lon);
    if (http_get(url, parser_sink, p) == ESP_OK && p->n > 0) {
        ESP_LOGI(TAG, "%d forecast steps for %s", p->n, place);
        build_and_store(entries, p->n, place[0] ? place : "?", lat, lon);
    } else {
        ESP_LOGW(TAG, "forecast fetch failed");
    }
    free(p);
    free(entries);
done:
    atomic_store(&s_busy, false);
    vTaskDelete(NULL);
}

void wx_fetch_kick(void)
{
    weather_t wx;
    weather_get(&wx);
    if (wx.valid && time(NULL) - wx.updated < MIN_AGE_S) {
        return;
    }
    if (atomic_exchange(&s_busy, true)) {
        return;
    }
    if (xTaskCreate(fetch_task, "wx_fetch", 8192, NULL, 4, NULL) != pdPASS) {
        atomic_store(&s_busy, false);
    }
}

bool wx_fetch_busy(void)
{
    return atomic_load(&s_busy);
}
