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
    /* Optional: the face's own choices (held in the face chooser); else
     * the dial and hand colours. */
    void (*options)(void);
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
extern const face_def_t face_pride;
extern const face_def_t face_pride_digital;

/* Dial colours of the textured faces (face_textured.c). */
int face_palette_count(void);
const char *face_palette_id(int idx);
const char *face_palette_name(int idx);   /* translated */
int face_palette_find(const char *id);    /* -1 if unknown */
/* Colours of the classic face in the current palette. */
void face_palette_classic(uint32_t *bg, uint32_t *tick, uint32_t *hand);

/*
 * The dial colour is one of the palettes above or any colour, stored as
 * "#RRGGBB". Faces without a pre-rendered dial per palette tint theirs.
 */
bool face_palette_valid(const char *id);
/* Name of the current choice: the palette's, or "#RRGGBB". */
const char *face_palette_current_name(void);
/* True with *rgb set for a free colour. */
bool face_palette_custom(uint32_t *rgb);
/* The colour to tint with; false for the default (silver): leave as is. */
bool face_tint_color(uint32_t *rgb);
/* Tint an image (dial, tubes) with that colour at opa; nothing for silver. */
void face_tint(lv_obj_t *img, lv_opa_t opa);
/* The hand colour (settings_hand_color()), for the hands, numbers and
 * segments: false for "Standard", the face's own. */
bool face_marks(void);
bool face_hand_color(uint32_t *rgb);
/* Tint hands (ARGB images) with the hand colour, if one is chosen. */
void face_tint_marks(lv_obj_t *img);
/* The hand colour, else `normal`. */
uint32_t face_marks_color(uint32_t normal);
/* Name of an id ("" = the face's own). */
const char *face_color_name(const char *id);
/* a mixed towards b by t/255. */
uint32_t face_mix(uint32_t a, uint32_t b, uint8_t t);
