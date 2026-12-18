/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Load face and language from NVS (defaults: first face, English) and
 * apply the language. Call once at boot, before the UI is created. */
void settings_init(void);

const char *settings_face(void);
const char *settings_lang(void);
const char *settings_palette(void);   /* dial colour of the textured faces */

/* Validate, persist and apply. Returns false for unknown values.
 * Safe from any task; the UI picks changes up via settings_generation(). */
bool settings_set_face(const char *id);
bool settings_set_lang(const char *code);
bool settings_set_palette(const char *id);

/* Small per-feature values (NVS namespace "watch"). Keys max 15 chars. */
bool settings_get_bool(const char *key, bool def);
void settings_set_bool(const char *key, bool val);
bool settings_get_blob(const char *key, void *buf, size_t *len);
void settings_set_blob(const char *key, const void *buf, size_t len);

/* Increments on every change; the LVGL task polls it to refresh. */
uint32_t settings_generation(void);

/* Colour of the hands, numbers and segments: "" for the face's own, else a
 * palette id or "#RRGGBB" (like the dial colour). */
const char *settings_hand_color(void);
bool settings_set_hand_color(const char *id);

#ifdef __cplusplus
}
#endif
