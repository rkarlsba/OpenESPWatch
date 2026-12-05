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
 *
 * Place search (weather app, long press) uses the location search behind
 * yr.no (www.yr.no/api/v0/locations/search, not an official API), parsed
 * with the same tokenizer. Both join the saved network for a moment if
 * Wi-Fi is off (wifi_mgr_temp_on).
 */

#include "wx_fetch.h"

#include <ctype.h>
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
#include "esp_timer.h"

#include "build_info.h"
#include "phone_link.h"
#include "settings.h"
#include "weather.h"
#include "wifi_mgr.h"

static const char *TAG = "wx_fetch";

#define USER_AGENT     WATCH_NAME "/" WATCH_VERSION " https://github.com/rkarlsba/OpenESPWatch"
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

typedef struct parser parser_t;

struct parser {
    void (*on_value)(parser_t *p, const char *v);
    void (*on_push)(parser_t *p);    /* optional, after an object/array opens */
    void *user;
    int uni, ulen;                   /* \uXXXX being read */
    frame_t stack[STACK_DEPTH];
    int depth;
    bool in_str, esc, expect_key;
    char tok[40];
    int tlen;
    bool in_lit;
    char key[24];
    entry_t *entries;
    int n;               /* entries filled; current is n-1 */
};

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

static void met_value(parser_t *p, const char *v)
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
    if (p->on_push) p->on_push(p);
}

static void end_literal(parser_t *p)
{
    if (p->in_lit) {
        p->tok[p->tlen] = '\0';
        p->on_value(p, p->tok);
        p->in_lit = false;
        p->tlen = 0;
    }
}

/* Append a code point from a \u escape as UTF-8 (BMP only, as JSON). */
static void put_utf8(parser_t *p, int cp)
{
    char u[3];
    int n = cp < 0x80 ? 1 : cp < 0x800 ? 2 : 3;
    if (n == 1) u[0] = (char)cp;
    else if (n == 2) { u[0] = (char)(0xC0 | cp >> 6); u[1] = (char)(0x80 | (cp & 0x3F)); }
    else { u[0] = (char)(0xE0 | cp >> 12); u[1] = (char)(0x80 | (cp >> 6 & 0x3F)); u[2] = (char)(0x80 | (cp & 0x3F)); }
    if (p->tlen + n < (int)sizeof(p->tok)) {
        memcpy(p->tok + p->tlen, u, n);
        p->tlen += n;
    }
}

static void feed(parser_t *p, const char *buf, int len)
{
    for (int i = 0; i < len; i++) {
        char c = buf[i];
        if (p->in_str) {
            if (p->ulen > 0) {
                int d = (c >= '0' && c <= '9') ? c - '0' : (c | 0x20) >= 'a' && (c | 0x20) <= 'f' ? (c | 0x20) - 'a' + 10 : 0;
                p->uni = p->uni * 16 + d;
                if (--p->ulen == 0) put_utf8(p, p->uni);
                continue;
            }
            if (p->esc) {
                p->esc = false;
                if (c == 'u') { p->uni = 0; p->ulen = 4; continue; }
                c = c == 'n' || c == 't' || c == 'r' ? ' ' : c;
                if (p->tlen < (int)sizeof(p->tok) - 1) p->tok[p->tlen++] = c;
                continue;
            }
            if (c == '\\') { p->esc = true; continue; }
            if (c == '"') {
                p->in_str = false;
                p->tok[p->tlen] = '\0';
                bool in_obj = p->depth > 0 && p->depth <= STACK_DEPTH && p->stack[p->depth - 1].type == 'o';
                if (in_obj && p->expect_key) strlcpy(p->key, p->tok, sizeof(p->key));
                else p->on_value(p, p->tok);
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
    p->on_value = met_value;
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

/* ---------- Network for a moment ---------- */

/* Make sure the watch is online; *temp is set if Wi-Fi was turned on for
 * this. False if no network is saved or joining failed. */
static bool net_up(bool *temp)
{
    *temp = false;
    if (wifi_mgr_state() == WIFI_MGR_CONNECTED) {
        return true;
    }
    if (!wifi_mgr_temp_on()) {
        return false;
    }
    *temp = true;
    for (int i = 0; i < 50 && wifi_mgr_state() != WIFI_MGR_CONNECTED; i++) {
        vTaskDelay(pdMS_TO_TICKS(500));
    }
    return wifi_mgr_state() == WIFI_MGR_CONNECTED;
}

/* Joining starts a forecast fetch (wifi_mgr kicks one); wait for it so
 * two TLS sessions never run at once. */
static void wait_fetch(int seconds)
{
    vTaskDelay(pdMS_TO_TICKS(500));
    for (int i = 0; i < seconds * 2 && atomic_load(&s_busy); i++) {
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

/* ---------- Place search ---------- */

static portMUX_TYPE s_search_mux = portMUX_INITIALIZER_UNLOCKED;
static wx_search_state_t s_search_state = WX_SEARCH_IDLE;
static wx_place_t s_results[WX_SEARCH_MAX];
static int s_nresults;
static char s_query[64];
static atomic_bool s_lingering = false;   /* search task keeps Wi-Fi up for a pick */
static atomic_bool s_pick = false;

/* yr returns up to 20 matches worldwide; keep them all, then rank. */
#define SEARCH_PARSE_MAX 20

typedef struct {
    wx_place_t places[SEARCH_PARSE_MAX];
    char region[40], country[40];
    int n;
} search_ctx_t;

static float dist2(const wx_place_t *p, float lat, float lon)
{
    float dy = p->lat - lat;
    float dx = (p->lon - lon) * cosf(lat * (float)M_PI / 180.0f);
    return dx * dx + dy * dy;
}

/* Nearest first (to the place the forecast is for: the phone's position,
 * the fixed place or the last forecast), dropping repeats of the same
 * name and region close together. */
static void rank(search_ctx_t *s)
{
    float lat, lon;
    bool here = weather_location(&lat, &lon, NULL, 0);
    for (int i = 1; here && i < s->n; i++) {
        wx_place_t p = s->places[i];
        float d = dist2(&p, lat, lon);
        int j = i - 1;
        while (j >= 0 && dist2(&s->places[j], lat, lon) > d) {
            s->places[j + 1] = s->places[j];
            j--;
        }
        s->places[j + 1] = p;
    }
    int k = 0;
    for (int i = 0; i < s->n; i++) {
        bool dup = false;
        for (int j = 0; j < k && !dup; j++) {
            dup = strcmp(s->places[j].name, s->places[i].name) == 0 &&
                  strcmp(s->places[j].region, s->places[i].region) == 0 &&
                  dist2(&s->places[j], s->places[i].lat, s->places[i].lon) < 0.0004f;   /* ~2 km */
        }
        if (!dup) s->places[k++] = s->places[i];
    }
    s->n = k;
}

static void search_finish_entry(search_ctx_t *s)
{
    if (s->n == 0) return;
    wx_place_t *pl = &s->places[s->n - 1];
    strlcpy(pl->region, s->region[0] ? s->region : s->country, sizeof(pl->region));
    s->region[0] = s->country[0] = '\0';
}

static void search_push(parser_t *p)
{
    search_ctx_t *s = p->user;
    /* An object in _embedded.location (_links.location only has links). */
    if (p->stack[p->depth - 1].type == 'o' && frame_name(p, 0)[0] == '\0' &&
        strcmp(frame_name(p, 1), "location") == 0 && strcmp(frame_name(p, 2), "_embedded") == 0 &&
        s->n < SEARCH_PARSE_MAX) {
        search_finish_entry(s);
        memset(&s->places[s->n++], 0, sizeof(wx_place_t));
    }
}

static void search_value(parser_t *p, const char *v)
{
    search_ctx_t *s = p->user;
    if (s->n == 0) return;
    wx_place_t *pl = &s->places[s->n - 1];
    const char *top = frame_name(p, 0), *parent = frame_name(p, 1);
    bool entry = top[0] == '\0' && strcmp(parent, "location") == 0 && strcmp(frame_name(p, 2), "_embedded") == 0;
    bool in_entry = parent[0] == '\0' && strcmp(frame_name(p, 2), "location") == 0 &&
                    strcmp(frame_name(p, 3), "_embedded") == 0;
    if (entry && strcmp(p->key, "name") == 0) {
        strlcpy(pl->name, v, sizeof(pl->name));
    } else if (!in_entry) {
        return;
    } else if (strcmp(top, "position") == 0) {
        if (strcmp(p->key, "lat") == 0) pl->lat = strtof(v, NULL);
        else if (strcmp(p->key, "lon") == 0) pl->lon = strtof(v, NULL);
    } else if (strcmp(p->key, "name") == 0) {
        if (strcmp(top, "region") == 0) strlcpy(s->region, v, sizeof(s->region));
        else if (strcmp(top, "country") == 0) strlcpy(s->country, v, sizeof(s->country));
    }
}

static void set_search(wx_search_state_t st, const search_ctx_t *s)
{
    taskENTER_CRITICAL(&s_search_mux);
    s_search_state = st;
    if (s) {
        s_nresults = 0;
        for (int i = 0; i < s->n && s_nresults < WX_SEARCH_MAX; i++) {
            if (s->places[i].name[0]) s_results[s_nresults++] = s->places[i];
        }
    }
    taskEXIT_CRITICAL(&s_search_mux);
}

static atomic_bool s_requery = false;
static const char *search_lang(void);

static void do_search(void)
{
    const char *lang = search_lang();
    char query[sizeof(s_query)];
    taskENTER_CRITICAL(&s_search_mux);
    memcpy(query, s_query, sizeof(query));
    taskEXIT_CRITICAL(&s_search_mux);
    char url[256];
    int n = snprintf(url, sizeof(url), "https://www.yr.no/api/v0/locations/search?language=%s&q=", lang);
    for (const unsigned char *c = (const unsigned char *)query; *c && n < (int)sizeof(url) - 4; c++) {
        n += isalnum(*c) ? snprintf(url + n, sizeof(url) - n, "%c", *c)
                         : snprintf(url + n, sizeof(url) - n, "%%%02X", *c);
    }

    parser_t *p = calloc(1, sizeof(*p));
    search_ctx_t *s = calloc(1, sizeof(*s));
    if (p && s) {
        p->on_value = search_value;
        p->on_push = search_push;
        p->user = s;
        if (http_get(url, parser_sink, p) == ESP_OK) {
            search_finish_entry(s);
            rank(s);
            ESP_LOGI(TAG, "search \"%s\": %d places", query, s->n);
            set_search(WX_SEARCH_DONE, s);
        } else {
            set_search(WX_SEARCH_FAILED, NULL);
        }
    } else {
        set_search(WX_SEARCH_FAILED, NULL);
    }
    free(p);
    free(s);
}

static void search_task(void *arg)
{
    (void)arg;
    bool temp;
    if (!net_up(&temp)) {
        set_search(temp ? WX_SEARCH_FAILED : WX_SEARCH_NO_WIFI, NULL);
        if (temp) wifi_mgr_temp_off();
        atomic_store(&s_lingering, false);
        vTaskDelete(NULL);
        return;
    }
    wait_fetch(45);
    do_search();

    /* On a temporary connection, stay online for a minute so another
     * search or a pick doesn't have to join the network again. */
    if (temp) {
        for (int i = 0; i < 120; i++) {
            if (atomic_exchange(&s_requery, false)) {
                do_search();
                i = 0;
            }
            if (atomic_load(&s_pick)) break;
            vTaskDelay(pdMS_TO_TICKS(500));
        }
        /* Last chance for a new query to be noticed before letting go. */
        atomic_store(&s_lingering, false);
        if (atomic_exchange(&s_pick, false)) {
            wx_fetch_kick();
            wait_fetch(60);
        }
        if (atomic_exchange(&s_requery, false)) {
            set_search(WX_SEARCH_FAILED, NULL);
        }
        wifi_mgr_temp_off();
    }
    atomic_store(&s_lingering, false);
    vTaskDelete(NULL);
}

static int64_t s_phone_query_us;   /* when the phone was asked; 0 = not */

/* The yr search languages; names come back localised. */
static const char *search_lang(void)
{
    const char *l = settings_lang();
    return strcmp(l, "nb") == 0 || strcmp(l, "nn") == 0 || strcmp(l, "se") == 0 ? l : "en";
}

void wx_search_phone_result(const char *payload, size_t len)
{
    char buf[600];
    if (len >= sizeof(buf)) len = sizeof(buf) - 1;
    memcpy(buf, payload, len);
    buf[len] = '\0';
    char *save = NULL;
    char *q = strtok_r(buf, "\n", &save);
    search_ctx_t *s = calloc(1, sizeof(*s));
    if (!q || !s) {
        free(s);
        return;
    }
    taskENTER_CRITICAL(&s_search_mux);
    bool current = strcmp(q, s_query) == 0;
    taskEXIT_CRITICAL(&s_search_mux);
    if (!current) {
        free(s);   /* an answer to an older query */
        return;
    }
    for (char *line = strtok_r(NULL, "\n", &save); line && s->n < SEARCH_PARSE_MAX;
         line = strtok_r(NULL, "\n", &save)) {
        char *f[4], *fs = NULL;
        int k = 0;
        for (char *x = strtok_r(line, "|", &fs); x && k < 4; x = strtok_r(NULL, "|", &fs)) f[k++] = x;
        if (k < 4) continue;
        wx_place_t *pl = &s->places[s->n++];
        strlcpy(pl->name, f[0], sizeof(pl->name));
        strlcpy(pl->region, f[1], sizeof(pl->region));
        pl->lat = strtof(f[2], NULL);
        pl->lon = strtof(f[3], NULL);
    }
    s_phone_query_us = 0;
    rank(s);
    set_search(WX_SEARCH_DONE, s);
    free(s);
}

void wx_search_start(const char *query)
{
    taskENTER_CRITICAL(&s_search_mux);
    strlcpy(s_query, query, sizeof(s_query));
    s_search_state = WX_SEARCH_BUSY;
    taskEXIT_CRITICAL(&s_search_mux);
    if (phone_link_up()) {
        /* Where to rank from, so the phone sends the nearest matches. */
        char req[128];
        float lat, lon;
        int n = snprintf(req, sizeof(req), "search\t%s\t%s", search_lang(), query);
        if (weather_location(&lat, &lon, NULL, 0)) {
            snprintf(req + n, sizeof(req) - n, "\t%.3f|%.3f", lat, lon);
        }
        if (phone_link_request(req)) {
            s_phone_query_us = esp_timer_get_time();
            return;
        }
    }
    s_phone_query_us = 0;
    if (atomic_exchange(&s_lingering, true)) {
        /* The previous search still holds the connection: reuse it. */
        atomic_store(&s_requery, true);
        return;
    }
    atomic_store(&s_pick, false);
    if (xTaskCreate(search_task, "wx_search", 8192, NULL, 4, NULL) != pdPASS) {
        atomic_store(&s_lingering, false);
        set_search(WX_SEARCH_FAILED, NULL);
    }
}

wx_search_state_t wx_search_result(wx_place_t *out, int max, int *n)
{
    /* The phone went quiet (link dropped, app busy): give up. */
    if (s_phone_query_us && esp_timer_get_time() - s_phone_query_us > 10 * 1000000LL) {
        s_phone_query_us = 0;
        set_search(WX_SEARCH_FAILED, NULL);
    }
    taskENTER_CRITICAL(&s_search_mux);
    wx_search_state_t st = s_search_state;
    int k = s_nresults < max ? s_nresults : max;
    for (int i = 0; out && i < k; i++) out[i] = s_results[i];
    taskEXIT_CRITICAL(&s_search_mux);
    if (n) *n = k;
    return st;
}

static void fetch_now_task(void *arg)
{
    (void)arg;
    bool temp;
    if (net_up(&temp)) {
        wx_fetch_kick();
        wait_fetch(60);
    }
    if (temp) wifi_mgr_temp_off();
    vTaskDelete(NULL);
}

void wx_fetch_now(void)
{
    if (phone_link_up() && phone_link_request("weather")) {
        return;   /* the phone fetches and pushes it */
    }
    if (atomic_load(&s_lingering)) {
        atomic_store(&s_pick, true);
        return;
    }
    xTaskCreate(fetch_now_task, "wx_now", 3072, NULL, 3, NULL);
}
