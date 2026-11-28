/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

#include <stdbool.h>
#include <time.h>

#include "lvgl.h"
#include "i18n.h"

/*
 * A watch face draws into a full-screen container (`root`) owned by the
 * face manager (watch_face.c). Switching faces cleans the container and
 * calls destroy() so the face can drop its static object pointers.
 */
typedef struct {
    const char *id;            /* stable id used in NVS and over BLE */
    i18n_str_t name;           /* translated display name */
    bool (*available)(void);   /* optional: false if assets are missing */
    void (*create)(lv_obj_t *root);
    void (*update)(const struct tm *now);  /* called when the second changes */
    void (*destroy)(void);
} face_def_t;

extern const face_def_t face_classic;
extern const face_def_t face_guilloche;
extern const face_def_t face_sunburst;
extern const face_def_t face_diver;
extern const face_def_t face_pilot;
extern const face_def_t face_bauhaus;
extern const face_def_t face_lcd;
extern const face_def_t face_led;
extern const face_def_t face_modern;
extern const face_def_t face_nixie;

/* Dial colours of the textured faces (face_textured.c). */
int face_palette_count(void);
const char *face_palette_id(int idx);
const char *face_palette_name(int idx);   /* translated */
int face_palette_find(const char *id);    /* -1 if unknown */
/* Colours of the classic face in the current palette. */
void face_palette_classic(uint32_t *bg, uint32_t *tick, uint32_t *hand);
