#include "components.h"

lv_obj_t *ui_card_create(lv_obj_t *parent)
{
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_remove_style_all(card);
    lv_obj_add_style(card, &th_style_card, 0);
    lv_obj_set_style_pad_all(card, TH_PAD_CARD, 0);
    lv_obj_set_size(card, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    return card;
}

lv_obj_t *ui_section_header_create(lv_obj_t *parent, const char *text)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, TH_FONT_CAPTION, 0);
    lv_obj_set_style_text_color(label, TH_COLOR_TEXT_2, 0);
    lv_obj_set_style_text_letter_space(label, 1, 0);
    lv_obj_set_style_pad_left(label, TH_PAD_CARD, 0);   // alineado con el texto de la tarjeta
    return label;
}
