/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * Horizontal slide animations for screens that follow a swipe. Uses the
 * translate_x style, so layout is not recalculated per frame; only the
 * moving area is redrawn.
 */

#include "ui_anim.h"

static void set_x(void *obj, int32_t v)
{
    lv_obj_set_style_translate_x(obj, v, 0);
}

static void out_done(lv_anim_t *a)
{
    lv_obj_t *obj = a->var;
    void (*done)(lv_obj_t *) = lv_anim_get_user_data(a);
    lv_obj_set_style_translate_x(obj, 0, 0);
    if (done) {
        done(obj);
    }
}

static void start(lv_obj_t *obj, int32_t from, int32_t to, lv_anim_completed_cb_t cb, void *user)
{
    lv_anim_delete(obj, set_x);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, obj);
    lv_anim_set_exec_cb(&a, set_x);
    lv_anim_set_values(&a, from, to);
    lv_anim_set_duration(&a, UI_SLIDE_MS);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_set_completed_cb(&a, cb);
    lv_anim_set_user_data(&a, user);
    set_x(obj, from);
    lv_anim_start(&a);
}

void ui_slide_in(lv_obj_t *obj, int32_t from_x)
{
    start(obj, from_x, 0, NULL, NULL);
}

void ui_slide_out(lv_obj_t *obj, int32_t to_x, void (*done)(lv_obj_t *obj))
{
    start(obj, lv_obj_get_style_translate_x(obj, 0), to_x, out_done, (void *)done);
}

void ui_slide_done_hide(lv_obj_t *obj)
{
    lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
}

void ui_slide_done_delete(lv_obj_t *obj)
{
    lv_obj_delete_async(obj);
}
