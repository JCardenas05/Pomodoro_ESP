#include "components.h"

/* El estado se guarda en LV_STATE_CHECKED del círculo; hijo 0 = icono check. */

static void scale_anim_cb(void *obj, int32_t v)
{
    lv_obj_set_style_transform_scale(obj, v, 0);
}

static void opa_anim_cb(void *obj, int32_t v)
{
    lv_obj_set_style_opa(obj, (lv_opa_t)v, 0);
}

static void pop(lv_obj_t *obj, int32_t from_scale, uint32_t delay_ms)
{
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, obj);
    lv_anim_set_delay(&a, delay_ms);
    lv_anim_set_duration(&a, TH_ANIM_SLOW_MS);
    lv_anim_set_path_cb(&a, lv_anim_path_overshoot);   // pequeño rebote al llegar
    lv_anim_set_exec_cb(&a, scale_anim_cb);
    lv_anim_set_values(&a, from_scale, LV_SCALE_NONE);
    lv_anim_start(&a);
}

lv_obj_t *ui_check_create(lv_obj_t *parent, int32_t diameter)
{
    lv_obj_t *check = lv_obj_create(parent);
    lv_obj_remove_style_all(check);
    lv_obj_set_size(check, diameter, diameter);
    lv_obj_set_style_radius(check, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(check, 2, 0);
    lv_obj_set_style_border_color(check, TH_COLOR_TEXT_3, 0);
    lv_obj_set_style_bg_color(check, TH_COLOR_GREEN, 0);
    lv_obj_set_style_bg_opa(check, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_color(check, TH_COLOR_GREEN, LV_STATE_CHECKED);
    lv_obj_set_style_bg_opa(check, LV_OPA_COVER, LV_STATE_CHECKED);
    lv_obj_set_style_transform_pivot_x(check, LV_PCT(50), 0);
    lv_obj_set_style_transform_pivot_y(check, LV_PCT(50), 0);
    lv_obj_remove_flag(check, LV_OBJ_FLAG_SCROLLABLE);

    const lv_font_t *font = diameter <= 24 ? TH_FONT_ICON_SM
                          : diameter <= 32 ? TH_FONT_ICON
                          : diameter <= 44 ? TH_FONT_ICON_MD
                          : TH_FONT_ICON_LG;
    lv_obj_t *icon = lv_label_create(check);
    lv_label_set_text(icon, TH_ICON_CHECK);
    lv_obj_set_style_text_font(icon, font, 0);
    lv_obj_set_style_text_color(icon, TH_COLOR_TEXT, 0);
    lv_obj_set_style_transform_pivot_x(icon, LV_PCT(50), 0);
    lv_obj_set_style_transform_pivot_y(icon, LV_PCT(50), 0);
    lv_obj_center(icon);
    lv_obj_add_flag(icon, LV_OBJ_FLAG_HIDDEN);
    return check;
}

bool ui_check_is_checked(lv_obj_t *check)
{
    return lv_obj_has_state(check, LV_STATE_CHECKED);
}

void ui_check_set_checked(lv_obj_t *check, bool checked, bool anim)
{
    lv_obj_t *icon = lv_obj_get_child(check, 0);
    lv_anim_delete(check, scale_anim_cb);
    lv_anim_delete(icon, scale_anim_cb);
    lv_anim_delete(icon, opa_anim_cb);
    lv_obj_set_style_transform_scale(check, LV_SCALE_NONE, 0);
    lv_obj_set_style_transform_scale(icon, LV_SCALE_NONE, 0);
    lv_obj_set_style_opa(icon, LV_OPA_COVER, 0);

    if (!checked) {
        lv_obj_remove_state(check, LV_STATE_CHECKED);
        lv_obj_add_flag(icon, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    lv_obj_add_state(check, LV_STATE_CHECKED);
    lv_obj_remove_flag(icon, LV_OBJ_FLAG_HIDDEN);
    if (!anim) return;

    // El círculo se rellena "saltando" y el check aparece un instante después
    pop(check, LV_SCALE_NONE * 6 / 10, 0);
    lv_obj_set_style_opa(icon, LV_OPA_TRANSP, 0);
    lv_obj_set_style_transform_scale(icon, LV_SCALE_NONE / 3, 0);
    pop(icon, LV_SCALE_NONE / 3, 90);

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, icon);
    lv_anim_set_delay(&a, 90);
    lv_anim_set_duration(&a, TH_ANIM_FAST_MS);
    lv_anim_set_exec_cb(&a, opa_anim_cb);
    lv_anim_set_values(&a, LV_OPA_TRANSP, LV_OPA_COVER);
    lv_anim_start(&a);
}
