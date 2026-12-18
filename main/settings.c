/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Persistent user settings (watch face, dial colour, language) in NVS. */

#include "settings.h"

#include <stdatomic.h>
#include <string.h>

#include "esp_log.h"
#include "nvs.h"

#include "i18n.h"
#include "watch_face.h"
#include "faces/face.h"

static const char *TAG = "settings";

#define NVS_NS "watch"

static char s_face[16];
static char s_lang[8] = "en";
static char s_palette[16];
static char s_hands[16];       /* hand colour, "" = standard */
static bool s_hands_loaded;
static atomic_uint s_gen = 0;

static void load(const char *key, char *buf, size_t len)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) != ESP_OK) {
        return;
    }
    size_t n = len;
    char tmp[16];
    if (n <= sizeof(tmp) && nvs_get_str(h, key, tmp, &n) == ESP_OK) {
        strlcpy(buf, tmp, len);
    }
    nvs_close(h);
}

static void store(const char *key, const char *val)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) != ESP_OK) {
        return;
    }
    if (nvs_set_str(h, key, val) == ESP_OK) {
        nvs_commit(h);
    }
    nvs_close(h);
}

void settings_init(void)
{
    strlcpy(s_face, watch_face_id(0), sizeof(s_face));
    load("face", s_face, sizeof(s_face));
    load("lang", s_lang, sizeof(s_lang));
    strlcpy(s_palette, face_palette_id(0), sizeof(s_palette));
    load("palette", s_palette, sizeof(s_palette));
    if (!face_palette_valid(s_palette)) {
        strlcpy(s_palette, face_palette_id(0), sizeof(s_palette));
    }
    if (watch_face_find(s_face) < 0) {
        strlcpy(s_face, watch_face_id(0), sizeof(s_face));
    }
    if (i18n_lang_find(s_lang) < 0) {
        strlcpy(s_lang, "en", sizeof(s_lang));
    }
    i18n_set_lang(s_lang);
    ESP_LOGI(TAG, "face=%s lang=%s", s_face, s_lang);
}

const char *settings_face(void) { return s_face; }
const char *settings_lang(void) { return s_lang; }
const char *settings_palette(void) { return s_palette; }

bool settings_set_palette(const char *id)
{
    if (!face_palette_valid(id)) {
        return false;
    }
    strlcpy(s_palette, id, sizeof(s_palette));
    store("palette", s_palette);
    atomic_fetch_add(&s_gen, 1);
    ESP_LOGI(TAG, "palette -> %s", s_palette);
    return true;
}

bool settings_set_face(const char *id)
{
    if (watch_face_find(id) < 0) {
        return false;
    }
    if (strcmp(id, s_face) != 0) {
        /* A new face starts with its standard hands. */
        s_hands_loaded = true;
        s_hands[0] = '\0';
        store("hands", s_hands);
    }
    strlcpy(s_face, id, sizeof(s_face));
    store("face", s_face);
    atomic_fetch_add(&s_gen, 1);
    ESP_LOGI(TAG, "face -> %s", s_face);
    return true;
}

bool settings_set_lang(const char *code)
{
    if (i18n_lang_find(code) < 0) {
        return false;
    }
    strlcpy(s_lang, code, sizeof(s_lang));
    i18n_set_lang(s_lang);
    store("lang", s_lang);
    atomic_fetch_add(&s_gen, 1);
    ESP_LOGI(TAG, "lang -> %s", s_lang);
    return true;
}

uint32_t settings_generation(void)
{
    return atomic_load(&s_gen);
}

bool settings_get_bool(const char *key, bool def)
{
    nvs_handle_t h;
    uint8_t v = def;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        nvs_get_u8(h, key, &v);
        nvs_close(h);
    }
    return v != 0;
}

void settings_set_bool(const char *key, bool val)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) == ESP_OK) {
        if (nvs_set_u8(h, key, val) == ESP_OK) {
            nvs_commit(h);
        }
        nvs_close(h);
    }
}

bool settings_get_blob(const char *key, void *buf, size_t *len)
{
    nvs_handle_t h;
    bool ok = false;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        ok = nvs_get_blob(h, key, buf, len) == ESP_OK;
        nvs_close(h);
    }
    return ok;
}

void settings_set_blob(const char *key, const void *buf, size_t len)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) == ESP_OK) {
        if (nvs_set_blob(h, key, buf, len) == ESP_OK) {
            nvs_commit(h);
        }
        nvs_close(h);
    }
}


const char *settings_hand_color(void)
{
    if (!s_hands_loaded) {
        s_hands_loaded = true;
        load("hands", s_hands, sizeof(s_hands));
        if (s_hands[0] && !face_palette_valid(s_hands)) s_hands[0] = '\0';
    }
    return s_hands;
}

bool settings_set_hand_color(const char *id)
{
    if (id[0] && !face_palette_valid(id)) return false;
    strlcpy(s_hands, id, sizeof(s_hands));
    s_hands_loaded = true;
    store("hands", s_hands);
    atomic_fetch_add(&s_gen, 1);
    return true;
}
