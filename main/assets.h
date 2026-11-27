/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Memory-map the asset image in the "storage" partition (see
 * tools/pack_assets.py). Reads go through the flash cache exactly like
 * code and constants in the app partition, so there is no speed penalty. */
void assets_init(void);

/* Pointer to an asset by name (file name without .bin), or NULL if the
 * storage partition has not been flashed or lacks it. */
const uint8_t *assets_get(const char *name, size_t *size);

#ifdef __cplusplus
}
#endif
