/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * Bitmap assets in the "storage" partition (tools/pack_assets.py). The
 * header and the UI icons are mapped at boot; watch face bitmaps are
 * mapped one at a time when asked for and released together when the face
 * changes, as all of them would not fit the cache's address space.
 */

#include "assets.h"

#include <string.h>

#include "esp_log.h"
#include "esp_partition.h"

static const char *TAG = "assets";

#define MAX_ON_DEMAND 24

typedef struct {
    char magic[4];
    uint32_t count;
    uint32_t total;
    uint32_t resident;
} header_t;

typedef struct {
    char name[32];
    uint32_t offset;
    uint32_t size;
} entry_t;

static const esp_partition_t *s_part;
static const uint8_t *s_base;
static const header_t *s_hdr;
static const entry_t *s_entries;

static struct {
    const entry_t *entry;
    const uint8_t *ptr;
    esp_partition_mmap_handle_t handle;
} s_maps[MAX_ON_DEMAND];
static int s_nmaps;

void assets_init(void)
{
    s_part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "storage");
    if (!s_part) {
        ESP_LOGE(TAG, "no storage partition");
        return;
    }
    header_t hdr;
    if (esp_partition_read(s_part, 0, &hdr, sizeof(hdr)) != ESP_OK ||
        memcmp(hdr.magic, "RWA2", 4) != 0 || hdr.total > s_part->size || hdr.resident > hdr.total) {
        ESP_LOGE(TAG, "no asset image in storage; flash it with `idf.py flash`");
        return;
    }
    const void *ptr;
    esp_partition_mmap_handle_t handle;
    esp_err_t err = esp_partition_mmap(s_part, 0, hdr.resident, ESP_PARTITION_MMAP_DATA, &ptr, &handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "mmap failed: %s", esp_err_to_name(err));
        return;
    }
    s_base = ptr;
    s_hdr = ptr;
    s_entries = (const entry_t *)(s_base + sizeof(header_t));
    ESP_LOGI(TAG, "%lu assets, %lu KB, %lu KB mapped", (unsigned long)hdr.count,
             (unsigned long)(hdr.total / 1024), (unsigned long)(hdr.resident / 1024));
}

static const uint8_t *map(const entry_t *e)
{
    for (int i = 0; i < s_nmaps; i++) {
        if (s_maps[i].entry == e) return s_maps[i].ptr;
    }
    if (s_nmaps == MAX_ON_DEMAND) {
        ESP_LOGE(TAG, "too many mapped assets for %s", e->name);
        return NULL;
    }
    const void *ptr;
    esp_err_t err = esp_partition_mmap(s_part, e->offset, e->size, ESP_PARTITION_MMAP_DATA, &ptr,
                                       &s_maps[s_nmaps].handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "mmap %s failed: %s", e->name, esp_err_to_name(err));
        return NULL;
    }
    s_maps[s_nmaps].entry = e;
    s_maps[s_nmaps].ptr = ptr;
    return s_maps[s_nmaps++].ptr;
}

static const entry_t *find(const char *name)
{
    for (uint32_t i = 0; s_hdr && i < s_hdr->count; i++) {
        if (strncmp(s_entries[i].name, name, sizeof(s_entries[i].name)) == 0) return &s_entries[i];
    }
    ESP_LOGW(TAG, "missing asset %s", name);
    return NULL;
}

const uint8_t *assets_get(const char *name, size_t *size)
{
    const entry_t *e = find(name);
    if (!e) {
        return NULL;
    }
    if (size) {
        *size = e->size;
    }
    return e->offset + e->size <= s_hdr->resident ? s_base + e->offset : map(e);
}

size_t assets_size(const char *name)
{
    const entry_t *e = find(name);
    return e ? e->size : 0;
}

bool assets_read(const char *name, size_t offset, void *buf, size_t len)
{
    const entry_t *e = find(name);
    if (!e || offset > e->size || len > e->size - offset) return false;
    return esp_partition_read(s_part, e->offset + offset, buf, len) == ESP_OK;
}

void assets_release(void)
{
    for (int i = 0; i < s_nmaps; i++) {
        esp_partition_munmap(s_maps[i].handle);
    }
    s_nmaps = 0;
}
