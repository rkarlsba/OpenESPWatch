/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Memory-map the asset image's header and UI icons in the "storage"
 * partition (see tools/pack_assets.py). Reads go through the flash cache
 * exactly like code and constants in the app partition, so there is no
 * speed penalty. */
void assets_init(void);

/* Pointer to an asset by name (file name without .bin), or NULL if the
 * storage partition has not been flashed or lacks it. */
const uint8_t *assets_get(const char *name, size_t *size);

/* Size of an asset (0 if missing), and a copy of part of it read straight
 * from flash: no mapping, so safe from any task (e.g. streaming a sound). */
size_t assets_size(const char *name);
bool assets_read(const char *name, size_t offset, void *buf, size_t len);

/* Unmap the watch face assets mapped on demand by assets_get(); their
 * pointers become invalid. Called by the face manager between faces. */
void assets_release(void);

#ifdef __cplusplus
}
#endif
