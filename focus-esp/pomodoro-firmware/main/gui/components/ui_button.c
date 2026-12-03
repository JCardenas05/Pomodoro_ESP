#include "components.h"

/* Hijos: 0 = icono, 1 = texto. El tipo se guarda en user_data. */
#define BTN_ICON  0
#define BTN_TEXT  1

lv_obj_t *ui_button_create(lv_obj_t *parent, ui_button_kind_t kind, const char *icon, const char *text)
{
    lv_obj_t *btn = lv_obj_create(parent);
    lv_obj_remove_style_all(btn);
    lv_obj_set_user_data(btn, (void *)(intptr_t)kind);
    lv_obj_set_size(btn, LV_SIZE_CONTENT, TH_BUTTON_HEIGHT);
    lv_obj_set_style_radius(btn, TH_RADIUS_BUTTON, 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_hor(btn, 18, 0);
    lv_obj_set_style_pad_column(btn, 6, 0);
    lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_remove_flag(btn, LV_OBJ_FLAG_SCROLLABLE);
    th_make_pressable(btn);

    lv_obj_t *icon_lbl = lv_label_create(btn);
    lv_obj_set_style_text_font(icon_lbl, TH_FONT_ICON, 0);
    if (icon) lv_label_set_text(icon_lbl, icon);
    else lv_obj_add_flag(icon_lbl, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t *text_lbl = lv_label_create(btn);
    lv_obj_set_style_text_font(text_lbl, TH_FONT_HEADLINE, 0);
    if (text) lv_label_set_text(text_lbl, text);
    else lv_obj_add_flag(text_lbl, LV_OBJ_FLAG_HIDDEN);

    ui_button_set_color(btn, TH_COLOR_BLUE);
    return btn;
}

void ui_button_set_color(lv_obj_t *btn, lv_color_t color)
{
    ui_button_kind_t kind = (ui_button_kind_t)(intptr_t)lv_obj_get_user_data(btn);
    // Los estilos locales ganan al de th_make_pressable, que pondría SURFACE_2 al presionar
    if (kind == UI_BUTTON_PRIMARY) {
        lv_obj_set_style_bg_color(btn, color, 0);
        lv_obj_set_style_bg_color(btn, lv_color_darken(color, LV_OPA_30), LV_STATE_PRESSED);
        lv_obj_set_style_text_color(btn, TH_COLOR_TEXT, 0);
    } else {
        lv_obj_set_style_bg_color(btn, TH_COLOR_SURFACE_2, 0);
        lv_obj_set_style_bg_color(btn, TH_COLOR_SEPARATOR, LV_STATE_PRESSED);
        lv_obj_set_style_text_color(btn, color, 0);
    }
}
