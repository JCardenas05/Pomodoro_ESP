#include "components.h"

#define RING_MAX 1000

lv_obj_t *ui_ring_create(lv_obj_t *parent, int32_t diameter, int32_t thickness, lv_color_t color)
{
    lv_obj_t *ring = lv_arc_create(parent);
    lv_obj_remove_style_all(ring);              // sin perilla ni estilos del tema base
    lv_obj_set_size(ring, diameter, diameter);
    lv_obj_remove_flag(ring, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(ring, LV_OBJ_FLAG_SCROLLABLE);

    lv_arc_set_rotation(ring, 270);             // 0° arriba
    lv_arc_set_bg_angles(ring, 0, 360);
    lv_arc_set_range(ring, 0, RING_MAX);
    lv_arc_set_value(ring, 0);

    lv_obj_set_style_arc_width(ring, thickness, LV_PART_MAIN);
    lv_obj_set_style_arc_opa(ring, TH_OPA_TINT, LV_PART_MAIN);
    lv_obj_set_style_arc_rounded(ring, true, LV_PART_MAIN);
    lv_obj_set_style_arc_width(ring, thickness, LV_PART_INDICATOR);
    lv_obj_set_style_arc_opa(ring, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(ring, true, LV_PART_INDICATOR);

    ui_ring_set_color(ring, color);
    return ring;
}

void ui_ring_set_color(lv_obj_t *ring, lv_color_t color)
{
    lv_obj_set_style_arc_color(ring, color, LV_PART_MAIN);
    lv_obj_set_style_arc_color(ring, color, LV_PART_INDICATOR);
}

static void ring_anim_cb(void *ring, int32_t v)
{
    lv_arc_set_value(ring, v);
}

void ui_ring_set_progress(lv_obj_t *ring, int32_t permille, bool anim)
{
    if (permille < 0) permille = 0;
    if (permille > RING_MAX) permille = RING_MAX;

    lv_anim_delete(ring, ring_anim_cb);
    int32_t from = lv_arc_get_value(ring);
    if (!anim || from == permille) {
        lv_arc_set_value(ring, permille);
        return;
    }
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, ring);
    lv_anim_set_exec_cb(&a, ring_anim_cb);
    lv_anim_set_values(&a, from, permille);
    lv_anim_set_duration(&a, TH_ANIM_SLOW_MS);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_start(&a);
}
