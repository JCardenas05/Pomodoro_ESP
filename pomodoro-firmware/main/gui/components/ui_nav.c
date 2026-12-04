#include "components.h"

lv_obj_t *ui_nav_header_create(lv_obj_t *parent, const char *back_text, const char *title,
                               lv_event_cb_t on_back)
{
    lv_obj_t *bar = lv_obj_create(parent);
    lv_obj_remove_style_all(bar);
    lv_obj_set_size(bar, LV_PCT(100), TH_NAV_HEIGHT);
    lv_obj_remove_flag(bar, LV_OBJ_FLAG_SCROLLABLE);

    // Botón volver: icono + texto, sin fondo; al tocar se atenúa
    lv_obj_t *back = lv_obj_create(bar);
    lv_obj_remove_style_all(back);
    lv_obj_set_size(back, LV_SIZE_CONTENT, LV_PCT(100));
    lv_obj_set_style_pad_left(back, 4, 0);
    lv_obj_set_style_pad_right(back, TH_GAP, 0);
    lv_obj_set_style_pad_column(back, 2, 0);
    lv_obj_set_style_text_color(back, TH_COLOR_BLUE, 0);
    lv_obj_set_style_opa(back, LV_OPA_50, LV_STATE_PRESSED);
    lv_obj_set_flex_flow(back, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(back, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_ext_click_area(back, (TH_ROW_HEIGHT - TH_NAV_HEIGHT) / 2);
    lv_obj_add_flag(back, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(back, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_align(back, LV_ALIGN_LEFT_MID, 0, 0);
    if (on_back) lv_obj_add_event_cb(back, on_back, LV_EVENT_CLICKED, NULL);

    lv_obj_t *icon = lv_label_create(back);
    lv_label_set_text(icon, TH_ICON_BACK);
    lv_obj_set_style_text_font(icon, TH_FONT_ICON_MD, 0);
    if (back_text) {
        lv_obj_t *lbl = lv_label_create(back);
        lv_label_set_text(lbl, back_text);
        lv_obj_set_style_text_font(lbl, TH_FONT_BODY, 0);
    }

    if (title) {
        lv_obj_t *lbl = lv_label_create(bar);
        lv_label_set_text(lbl, title);
        lv_obj_set_style_text_font(lbl, TH_FONT_HEADLINE, 0);
        lv_obj_set_style_text_color(lbl, TH_COLOR_TEXT, 0);
        lv_obj_center(lbl);
    }
    return bar;
}

lv_obj_t *ui_nav_header_add_action(lv_obj_t *header, const char *icon, lv_event_cb_t cb, void *user_data)
{
    lv_obj_t *btn = lv_label_create(header);
    lv_label_set_text(btn, icon);
    lv_obj_set_style_text_font(btn, TH_FONT_ICON_MD, 0);
    lv_obj_set_style_text_color(btn, TH_COLOR_BLUE, 0);
    lv_obj_set_style_opa(btn, LV_OPA_50, LV_STATE_PRESSED);
    lv_obj_set_style_pad_hor(btn, TH_GAP, 0);
    lv_obj_set_ext_click_area(btn, 12);
    lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_align(btn, LV_ALIGN_RIGHT_MID, -4, 0);
    if (cb) lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, user_data);
    return btn;
}
