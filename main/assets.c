/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Bitmap assets in the "storage" partition, memory-mapped at boot. */

#include "assets.h"

#include <string.h>

#include "esp_log.h"
#include "esp_partition.h"

static const char *TAG = "assets";

typedef struct {
    char magic[4];
    uint32_t count;
    uint32_t total;
} header_t;

typedef struct {
    char name[32];
    uint32_t offset;
    uint32_t size;
} entry_t;

static const uint8_t *s_base = NULL;
static const header_t *s_hdr = NULL;
static const entry_t *s_entries = NULL;

void assets_init(void)
{
    const esp_partition_t *part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
                                                           ESP_PARTITION_SUBTYPE_ANY, "storage");
    if (!part) {
        ESP_LOGE(TAG, "no storage partition");
        return;
    }
    header_t hdr;
    if (esp_partition_read(part, 0, &hdr, sizeof(hdr)) != ESP_OK ||
        memcmp(hdr.magic, "RWA1", 4) != 0 || hdr.total > part->size) {
        ESP_LOGE(TAG, "no asset image in storage; flash it with `idf.py flash`");
        return;
    }
    const void *ptr;
    esp_partition_mmap_handle_t handle;
    esp_err_t err = esp_partition_mmap(part, 0, hdr.total, ESP_PARTITION_MMAP_DATA, &ptr, &handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "mmap failed: %s", esp_err_to_name(err));
        return;
    }
    s_base = ptr;
    s_hdr = ptr;
    s_entries = (const entry_t *)(s_base + sizeof(header_t));
    ESP_LOGI(TAG, "%lu assets, %lu KB mapped", (unsigned long)hdr.count, (unsigned long)(hdr.total / 1024));
}

const uint8_t *assets_get(const char *name, size_t *size)
{
    if (!s_hdr) {
        return NULL;
    }
    for (uint32_t i = 0; i < s_hdr->count; i++) {
        if (strncmp(s_entries[i].name, name, sizeof(s_entries[i].name)) == 0) {
            if (size) {
                *size = s_entries[i].size;
            }
            return s_base + s_entries[i].offset;
        }
    }
    ESP_LOGW(TAG, "missing asset %s", name);
    return NULL;
}
