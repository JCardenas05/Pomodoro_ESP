#include "components.h"

/* Hijos: 0 = icono, 1 = texto */
#define CHIP_ICON  0
#define CHIP_TEXT  1

lv_obj_t *ui_chip_create(lv_obj_t *parent, const char *icon, const char *text, lv_color_t color)
{
    lv_obj_t *chip = lv_obj_create(parent);
    lv_obj_remove_style_all(chip);
    lv_obj_set_size(chip, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_radius(chip, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(chip, TH_OPA_TINT, 0);
    lv_obj_set_style_pad_hor(chip, TH_GAP, 0);
    lv_obj_set_style_pad_ver(chip, 3, 0);
    lv_obj_set_style_pad_column(chip, 4, 0);
    lv_obj_set_flex_flow(chip, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(chip, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_remove_flag(chip, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *icon_lbl = lv_label_create(chip);
    lv_obj_set_style_text_font(icon_lbl, TH_FONT_ICON_SM, 0);
    lv_obj_t *text_lbl = lv_label_create(chip);
    lv_obj_set_style_text_font(text_lbl, TH_FONT_CAPTION, 0);

    ui_chip_set(chip, icon, text, color);
    return chip;
}

void ui_chip_set(lv_obj_t *chip, const char *icon, const char *text, lv_color_t color)
{
    lv_obj_t *icon_lbl = lv_obj_get_child(chip, CHIP_ICON);
    lv_obj_t *text_lbl = lv_obj_get_child(chip, CHIP_TEXT);

    lv_obj_set_style_bg_color(chip, color, 0);
    lv_obj_set_style_text_color(chip, color, 0);   // heredado por los dos labels

    if (icon) {
        lv_label_set_text(icon_lbl, icon);
        lv_obj_remove_flag(icon_lbl, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(icon_lbl, LV_OBJ_FLAG_HIDDEN);
    }
    lv_label_set_text(text_lbl, text ? text : "");
}

lv_obj_t *ui_chip_create_category(lv_obj_t *parent, uint8_t category)
{
    const th_category_t *cat = theme_category(category);
    return ui_chip_create(parent, cat->icon, cat->name, cat->color);
}

void ui_chip_set_category(lv_obj_t *chip, uint8_t category)
{
    const th_category_t *cat = theme_category(category);
    ui_chip_set(chip, cat->icon, cat->name, cat->color);
}
