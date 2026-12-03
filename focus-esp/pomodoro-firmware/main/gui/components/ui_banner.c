#include "components.h"

/*
 * Dos banners en lv_layer_top(), por encima de cualquier pantalla:
 *  - toast: pastilla con icono y texto que baja, espera y sube sola;
 *  - notificación: tarjeta con icono, título, subtítulo y acciones Hecha / Posponer.
 */

#define MARGIN_TOP        6
#define TOAST_H           36
#define TOAST_HIDE_DELAY  2600
#define NOTIFY_ICON       36
#define DONE_HOLD_MS      650     // tiempo que se ve el check antes de ocultarse

static lv_obj_t *s_toast;
static lv_obj_t *s_toast_icon;
static lv_obj_t *s_toast_text;

static lv_obj_t *s_notify;
static lv_obj_t *s_notify_icon_box;
static lv_obj_t *s_notify_icon;
static lv_obj_t *s_notify_check;
static lv_obj_t *s_notify_title;
static lv_obj_t *s_notify_subtitle;
static lv_obj_t *s_notify_actions;
static ui_notify_cb_t s_notify_cb;
static void *s_notify_user_data;
static bool s_notify_visible;
static bool s_notify_busy;       // ya se tocó una acción: ignora toques repetidos
static lv_timer_t *s_notify_timer;  // ocultar sin respuesta

static void anim_y_cb(void *obj, int32_t v)
{
    lv_obj_set_y(obj, v);
}

static int32_t hidden_y(lv_obj_t *obj)
{
    lv_obj_update_layout(obj);
    return -lv_obj_get_height(obj) - 12;   // fuera de pantalla, sombra incluida
}

static void apply_banner_style(lv_obj_t *obj, int32_t radius)
{
    lv_obj_remove_style_all(obj);
    lv_obj_set_style_radius(obj, radius, 0);
    lv_obj_set_style_bg_color(obj, TH_COLOR_SURFACE_2, 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_shadow_width(obj, 16, 0);
    lv_obj_set_style_shadow_color(obj, TH_COLOR_BG, 0);
    lv_obj_set_style_shadow_opa(obj, LV_OPA_60, 0);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_width(obj, lv_display_get_horizontal_resolution(NULL) - 2 * TH_PAD_SCREEN);
}

/* ------------------------------------------------------------------ */
/* Toast                                                               */
/* ------------------------------------------------------------------ */

static void create_toast(void)
{
    s_toast = lv_obj_create(lv_layer_top());
    apply_banner_style(s_toast, TOAST_H / 2);
    lv_obj_set_height(s_toast, TOAST_H);
    lv_obj_set_style_pad_hor(s_toast, 14, 0);
    lv_obj_set_style_pad_column(s_toast, 10, 0);
    lv_obj_set_flex_flow(s_toast, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(s_toast, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_align(s_toast, LV_ALIGN_TOP_MID, 0, -TOAST_H - 12);

    s_toast_icon = lv_label_create(s_toast);
    lv_obj_set_style_text_font(s_toast_icon, TH_FONT_ICON, 0);
    s_toast_text = lv_label_create(s_toast);
    lv_label_set_long_mode(s_toast_text, LV_LABEL_LONG_DOT);
    lv_obj_set_flex_grow(s_toast_text, 1);
    lv_obj_set_style_text_font(s_toast_text, TH_FONT_BODY, 0);
    lv_obj_set_style_text_color(s_toast_text, TH_COLOR_TEXT, 0);
}

void ui_toast_show(const char *icon, lv_color_t color, const char *text)
{
    lv_label_set_text(s_toast_icon, icon ? icon : "");
    lv_obj_set_style_text_color(s_toast_icon, color, 0);
    lv_label_set_text(s_toast_text, text ? text : "");
    lv_obj_move_foreground(s_toast);

    lv_anim_delete(s_toast, anim_y_cb);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, s_toast);
    lv_anim_set_exec_cb(&a, anim_y_cb);
    lv_anim_set_values(&a, hidden_y(s_toast), MARGIN_TOP);
    lv_anim_set_duration(&a, 320);
    lv_anim_set_path_cb(&a, lv_anim_path_overshoot);   // pequeño rebote tipo iOS
    lv_anim_set_playback_delay(&a, TOAST_HIDE_DELAY);
    lv_anim_set_playback_duration(&a, TH_ANIM_MS);
    lv_anim_start(&a);
}

/* ------------------------------------------------------------------ */
/* Notificación con acciones                                           */
/* ------------------------------------------------------------------ */

static void notify_hidden_cb(lv_anim_t *a)
{
    ui_notify_action_t action = (ui_notify_action_t)(intptr_t)lv_anim_get_user_data(a);
    ui_notify_cb_t cb = s_notify_cb;
    void *user_data = s_notify_user_data;
    s_notify_cb = NULL;
    s_notify_visible = false;
    lv_obj_add_flag(s_notify, LV_OBJ_FLAG_HIDDEN);
    if (cb) cb(action, user_data);
}

static void notify_hide(ui_notify_action_t action, uint32_t delay_ms)
{
    lv_timer_pause(s_notify_timer);
    lv_anim_delete(s_notify, anim_y_cb);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, s_notify);
    lv_anim_set_exec_cb(&a, anim_y_cb);
    lv_anim_set_values(&a, lv_obj_get_y(s_notify), hidden_y(s_notify));
    lv_anim_set_delay(&a, delay_ms);
    lv_anim_set_duration(&a, TH_ANIM_MS);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_in);
    lv_anim_set_user_data(&a, (void *)(intptr_t)action);
    lv_anim_set_completed_cb(&a, notify_hidden_cb);
    lv_anim_start(&a);
}

static void action_cb(lv_event_t *e)
{
    if (!s_notify_visible || s_notify_busy) return;
    s_notify_busy = true;
    ui_notify_action_t action = (ui_notify_action_t)(intptr_t)lv_event_get_user_data(e);

    if (action == UI_NOTIFY_DONE) {
        // El icono se convierte en el check verde animado y luego el banner sube
        lv_obj_add_flag(s_notify_icon, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_bg_opa(s_notify_icon_box, LV_OPA_TRANSP, 0);
        lv_obj_remove_flag(s_notify_check, LV_OBJ_FLAG_HIDDEN);
        ui_check_set_checked(s_notify_check, true, true);
        notify_hide(action, DONE_HOLD_MS);
    } else {
        notify_hide(action, 0);
    }
}

static void notify_timeout_cb(lv_timer_t *t)
{
    if (!s_notify_visible || s_notify_busy) return;
    s_notify_busy = true;
    notify_hide(UI_NOTIFY_DISMISSED, 0);
}

static void body_event_cb(lv_event_t *e)
{
    if (!s_notify_visible || s_notify_busy) return;
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_GESTURE) {
        lv_indev_t *indev = lv_indev_active();
        if (!indev || lv_indev_get_gesture_dir(indev) != LV_DIR_TOP) return;
        lv_indev_wait_release(indev);
        s_notify_busy = true;
        notify_hide(UI_NOTIFY_DISMISSED, 0);
    } else if (code == LV_EVENT_CLICKED) {
        s_notify_busy = true;
        notify_hide(UI_NOTIFY_OPEN, 0);
    }
}

static void create_notify(void)
{
    s_notify = lv_obj_create(lv_layer_top());
    apply_banner_style(s_notify, TH_RADIUS_CARD);
    lv_obj_set_height(s_notify, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(s_notify, TH_PAD_CARD, 0);
    lv_obj_set_style_pad_row(s_notify, 10, 0);
    lv_obj_set_flex_flow(s_notify, LV_FLEX_FLOW_COLUMN);
    lv_obj_align(s_notify, LV_ALIGN_TOP_MID, 0, -200);
    lv_obj_add_flag(s_notify, LV_OBJ_FLAG_HIDDEN);
    // Tocar el cuerpo abre; deslizar hacia arriba lo descarta. Los botones no hacen burbuja.
    lv_obj_add_flag(s_notify, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(s_notify, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(s_notify, body_event_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(s_notify, body_event_cb, LV_EVENT_GESTURE, NULL);
    s_notify_timer = lv_timer_create(notify_timeout_cb, UI_NOTIFY_TIMEOUT_MS, NULL);
    lv_timer_pause(s_notify_timer);

    // Cabecera: icono teñido + título y subtítulo
    lv_obj_t *head = lv_obj_create(s_notify);
    lv_obj_remove_style_all(head);
    lv_obj_remove_flag(head, LV_OBJ_FLAG_CLICKABLE);      // el toque llega al banner
    lv_obj_set_size(head, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_column(head, 10, 0);
    lv_obj_set_flex_flow(head, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(head, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_remove_flag(head, LV_OBJ_FLAG_SCROLLABLE);

    s_notify_icon_box = lv_obj_create(head);
    lv_obj_remove_style_all(s_notify_icon_box);
    lv_obj_set_size(s_notify_icon_box, NOTIFY_ICON, NOTIFY_ICON);
    lv_obj_set_style_radius(s_notify_icon_box, LV_RADIUS_CIRCLE, 0);
    lv_obj_remove_flag(s_notify_icon_box, LV_OBJ_FLAG_SCROLLABLE);
    s_notify_icon = lv_label_create(s_notify_icon_box);
    lv_obj_set_style_text_font(s_notify_icon, TH_FONT_ICON_MD, 0);
    lv_obj_center(s_notify_icon);
    s_notify_check = ui_check_create(s_notify_icon_box, NOTIFY_ICON);
    lv_obj_center(s_notify_check);
    lv_obj_remove_flag(s_notify_icon_box, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(s_notify_check, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *texts = lv_obj_create(head);
    lv_obj_remove_style_all(texts);
    lv_obj_set_height(texts, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(texts, 1);
    lv_obj_remove_flag(texts, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_flex_flow(texts, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(texts, 2, 0);
    s_notify_title = lv_label_create(texts);
    lv_label_set_long_mode(s_notify_title, LV_LABEL_LONG_DOT);
    lv_obj_set_width(s_notify_title, LV_PCT(100));
    lv_obj_set_style_text_font(s_notify_title, TH_FONT_HEADLINE, 0);
    lv_obj_set_style_text_color(s_notify_title, TH_COLOR_TEXT, 0);
    s_notify_subtitle = lv_label_create(texts);
    lv_label_set_long_mode(s_notify_subtitle, LV_LABEL_LONG_DOT);
    lv_obj_set_width(s_notify_subtitle, LV_PCT(100));
    lv_obj_set_style_text_font(s_notify_subtitle, TH_FONT_CAPTION, 0);
    lv_obj_set_style_text_color(s_notify_subtitle, TH_COLOR_TEXT_2, 0);

    // Acciones
    s_notify_actions = lv_obj_create(s_notify);
    lv_obj_remove_style_all(s_notify_actions);
    lv_obj_set_size(s_notify_actions, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_column(s_notify_actions, TH_GAP, 0);
    lv_obj_set_flex_flow(s_notify_actions, LV_FLEX_FLOW_ROW);
    lv_obj_remove_flag(s_notify_actions, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *snooze = ui_button_create(s_notify_actions, UI_BUTTON_SECONDARY, TH_ICON_SNOOZE, "Posponer");
    lv_obj_set_flex_grow(snooze, 1);
    lv_obj_set_style_bg_color(snooze, TH_COLOR_SEPARATOR, 0);   // contraste sobre SURFACE_2
    lv_obj_set_style_bg_color(snooze, TH_COLOR_TEXT_3, LV_STATE_PRESSED);
    lv_obj_add_event_cb(snooze, action_cb, LV_EVENT_CLICKED, (void *)(intptr_t)UI_NOTIFY_SNOOZE);

    lv_obj_t *done = ui_button_create(s_notify_actions, UI_BUTTON_PRIMARY, TH_ICON_CHECK, "Hecha");
    ui_button_set_color(done, TH_COLOR_GREEN);
    lv_obj_set_flex_grow(done, 1);
    lv_obj_add_event_cb(done, action_cb, LV_EVENT_CLICKED, (void *)(intptr_t)UI_NOTIFY_DONE);
}

void ui_notify_show(const char *icon, lv_color_t color, const char *title, const char *subtitle,
                    ui_notify_cb_t cb, void *user_data)
{
    s_notify_cb = cb;
    s_notify_user_data = user_data;
    s_notify_visible = true;

    lv_label_set_text(s_notify_icon, icon ? icon : TH_ICON_BELL);
    lv_obj_set_style_text_color(s_notify_icon, color, 0);
    lv_obj_remove_flag(s_notify_icon, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_bg_color(s_notify_icon_box, color, 0);
    lv_obj_set_style_bg_opa(s_notify_icon_box, TH_OPA_TINT, 0);
    ui_check_set_checked(s_notify_check, false, false);
    lv_obj_add_flag(s_notify_check, LV_OBJ_FLAG_HIDDEN);

    lv_label_set_text(s_notify_title, title ? title : "");
    lv_label_set_text(s_notify_subtitle, subtitle ? subtitle : "");
    if (subtitle) lv_obj_remove_flag(s_notify_subtitle, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(s_notify_subtitle, LV_OBJ_FLAG_HIDDEN);
    s_notify_busy = false;
    lv_timer_reset(s_notify_timer);
    lv_timer_resume(s_notify_timer);

    lv_obj_remove_flag(s_notify, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(s_notify);
    lv_anim_delete(s_notify, anim_y_cb);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, s_notify);
    lv_anim_set_exec_cb(&a, anim_y_cb);
    lv_anim_set_values(&a, hidden_y(s_notify), MARGIN_TOP);
    lv_anim_set_duration(&a, 360);
    lv_anim_set_path_cb(&a, lv_anim_path_overshoot);
    lv_anim_start(&a);
}

bool ui_notify_is_visible(void)
{
    return s_notify_visible;
}

void ui_banner_init(void)
{
    create_notify();
    create_toast();
}
