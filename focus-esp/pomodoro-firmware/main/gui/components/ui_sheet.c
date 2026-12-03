#include "components.h"

/*
 * Hoja de opciones al estilo iOS: capa oscura sobre la pantalla y una tarjeta que sube desde
 * abajo con un título, las opciones en fila y "Cancelar". Se crea al mostrarla y se borra al
 * cerrarla (vive en lv_layer_top(), debajo de los banners).
 */

#define SHEET_MAX_OPTIONS  3
#define OVERLAY_OPA        LV_OPA_50

static lv_obj_t *s_overlay;
static lv_obj_t *s_card;
static ui_sheet_cb_t s_cb;
static void *s_user_data;
static bool s_closing;

static void anim_y_cb(void *obj, int32_t v)
{
    lv_obj_set_y(obj, v);
}

static void anim_bg_opa_cb(void *obj, int32_t v)
{
    lv_obj_set_style_bg_opa(obj, (lv_opa_t)v, 0);
}

static void closed_cb(lv_anim_t *a)
{
    int index = (int)(intptr_t)lv_anim_get_user_data(a);
    ui_sheet_cb_t cb = s_cb;
    void *user_data = s_user_data;
    lv_obj_delete(s_overlay);
    s_overlay = NULL;
    s_card = NULL;
    s_cb = NULL;
    s_closing = false;
    if (cb) cb(index, user_data);
}

static void close_sheet(int index)
{
    if (!s_overlay || s_closing) return;
    s_closing = true;
    int32_t h = lv_obj_get_height(s_overlay);

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, s_card);
    lv_anim_set_exec_cb(&a, anim_y_cb);
    lv_anim_set_values(&a, lv_obj_get_y(s_card), h);
    lv_anim_set_duration(&a, TH_ANIM_MS);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_in);
    lv_anim_start(&a);

    lv_anim_init(&a);
    lv_anim_set_var(&a, s_overlay);
    lv_anim_set_exec_cb(&a, anim_bg_opa_cb);
    lv_anim_set_values(&a, OVERLAY_OPA, LV_OPA_TRANSP);
    lv_anim_set_duration(&a, TH_ANIM_MS);
    lv_anim_set_user_data(&a, (void *)(intptr_t)index);
    lv_anim_set_completed_cb(&a, closed_cb);
    lv_anim_start(&a);
}

static void option_cb(lv_event_t *e)
{
    close_sheet((int)(intptr_t)lv_event_get_user_data(e));
}

static void overlay_cb(lv_event_t *e)
{
    if (lv_event_get_target(e) == s_overlay) close_sheet(-1);   // toque fuera de la tarjeta
}

void ui_sheet_show(const char *title, const char *const *options, int count,
                   ui_sheet_cb_t cb, void *user_data)
{
    if (s_overlay) {                       // reemplaza a la anterior, que se cancela
        ui_sheet_cb_t old_cb = s_cb;
        void *old_data = s_user_data;
        lv_anim_delete(s_card, NULL);
        lv_anim_delete(s_overlay, NULL);
        lv_obj_delete(s_overlay);
        s_overlay = NULL;
        s_closing = false;
        if (old_cb) old_cb(-1, old_data);
    }
    if (count > SHEET_MAX_OPTIONS) count = SHEET_MAX_OPTIONS;
    s_cb = cb;
    s_user_data = user_data;

    s_overlay = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(s_overlay);
    lv_obj_set_size(s_overlay, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(s_overlay, TH_COLOR_BG, 0);
    lv_obj_set_style_bg_opa(s_overlay, LV_OPA_TRANSP, 0);
    lv_obj_add_flag(s_overlay, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(s_overlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(s_overlay, LV_OBJ_FLAG_GESTURE_BUBBLE);   // no navegar por debajo
    lv_obj_add_event_cb(s_overlay, overlay_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_move_background(s_overlay);                           // los banners quedan encima

    s_card = ui_card_create(s_overlay);
    lv_obj_set_width(s_card, LV_PCT(100));
    lv_obj_set_style_radius(s_card, TH_RADIUS_CARD, 0);
    lv_obj_set_style_pad_all(s_card, TH_PAD_CARD, 0);
    lv_obj_set_style_pad_bottom(s_card, TH_PAD_SCREEN + TH_RADIUS_CARD, 0);   // esquinas de abajo fuera
    lv_obj_set_style_pad_row(s_card, TH_GAP, 0);
    lv_obj_set_flex_flow(s_card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(s_card, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_remove_flag(s_card, LV_OBJ_FLAG_SCROLLABLE);

    if (title) {
        lv_obj_t *lbl = lv_label_create(s_card);
        lv_label_set_text(lbl, title);
        lv_label_set_long_mode(lbl, LV_LABEL_LONG_DOT);
        lv_obj_set_width(lbl, LV_PCT(100));
        lv_obj_set_style_text_align(lbl, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_font(lbl, TH_FONT_CAPTION, 0);
        lv_obj_set_style_text_color(lbl, TH_COLOR_TEXT_2, 0);
    }

    lv_obj_t *row = lv_obj_create(s_card);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_column(row, TH_GAP, 0);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    for (int i = 0; i < count; i++) {
        lv_obj_t *btn = ui_button_create(row, UI_BUTTON_SECONDARY, NULL, options[i]);
        lv_obj_set_flex_grow(btn, 1);
        lv_obj_add_event_cb(btn, option_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }

    lv_obj_t *cancel = ui_button_create(s_card, UI_BUTTON_SECONDARY, NULL, "Cancelar");
    lv_obj_set_width(cancel, LV_PCT(100));
    ui_button_set_color(cancel, TH_COLOR_TEXT_2);
    lv_obj_add_event_cb(cancel, option_cb, LV_EVENT_CLICKED, (void *)(intptr_t)-1);

    // Entrada: la capa se oscurece y la tarjeta sube
    lv_obj_update_layout(s_overlay);
    int32_t h = lv_obj_get_height(s_overlay);
    int32_t card_h = lv_obj_get_height(s_card);
    int32_t target = h - card_h + TH_RADIUS_CARD;

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, s_card);
    lv_anim_set_exec_cb(&a, anim_y_cb);
    lv_anim_set_values(&a, h, target);
    lv_anim_set_duration(&a, 320);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_start(&a);

    lv_anim_init(&a);
    lv_anim_set_var(&a, s_overlay);
    lv_anim_set_exec_cb(&a, anim_bg_opa_cb);
    lv_anim_set_values(&a, LV_OPA_TRANSP, OVERLAY_OPA);
    lv_anim_set_duration(&a, TH_ANIM_MS);
    lv_anim_start(&a);
}

bool ui_sheet_is_visible(void)
{
    return s_overlay != NULL;
}
