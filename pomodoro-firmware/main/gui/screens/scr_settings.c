/*
 * Ajustes (fase 7): brillo, atenuar/apagar la pantalla, voltear para pausar, duraciones del
 * pomodoro y estado de la batería. Cada cambio se guarda al momento (settings_set).
 */
#include "screens.h"
#include "theme.h"
#include "nav.h"
#include "components/components.h"
#include "settings.h"
#include "power.h"
#include "ST7789.h"
#include <stdio.h>

static lv_obj_t *s_scr;
static lv_obj_t *s_content;
static lv_obj_t *s_slider;
static lv_obj_t *s_flip_sw;
static lv_obj_t *s_battery_row;

/* ---- Filas con "− valor +" sobre una lista de valores ---- */

typedef enum { F_DIM, F_OFF, F_FOCUS, F_SHORT, F_LONG, F_COUNT } field_t;

typedef struct {
    const uint16_t *values;
    int count;
    lv_obj_t *value_lbl;
    lv_obj_t *minus;
    lv_obj_t *plus;
} stepper_t;

static const uint16_t k_dim[]   = { 0, 15, 30, 60, 120, 300 };            // s
static const uint16_t k_off[]   = { 0, 60, 300, 600, 1800 };              // s
static const uint16_t k_focus[] = { 15, 20, 25, 30, 40, 45, 50, 60, 90 }; // min
static const uint16_t k_short[] = { 3, 5, 10, 15 };
static const uint16_t k_long[]  = { 10, 15, 20, 30 };

static stepper_t s_steppers[F_COUNT] = {
    [F_DIM]   = { k_dim,   sizeof(k_dim) / sizeof(k_dim[0]) },
    [F_OFF]   = { k_off,   sizeof(k_off) / sizeof(k_off[0]) },
    [F_FOCUS] = { k_focus, sizeof(k_focus) / sizeof(k_focus[0]) },
    [F_SHORT] = { k_short, sizeof(k_short) / sizeof(k_short[0]) },
    [F_LONG]  = { k_long,  sizeof(k_long) / sizeof(k_long[0]) },
};

static uint16_t field_get(const settings_t *s, field_t f)
{
    switch (f) {
    case F_DIM:   return s->dim_after_s;
    case F_OFF:   return s->off_after_s;
    case F_FOCUS: return s->focus_min;
    case F_SHORT: return s->short_break_min;
    default:      return s->long_break_min;
    }
}

static void field_set(settings_t *s, field_t f, uint16_t v)
{
    switch (f) {
    case F_DIM:   s->dim_after_s = v; break;
    case F_OFF:   s->off_after_s = v; break;
    case F_FOCUS: s->focus_min = v; break;
    case F_SHORT: s->short_break_min = v; break;
    default:      s->long_break_min = v; break;
    }
}

static void fmt_value(field_t f, uint16_t v, char *buf, size_t size)
{
    if ((f == F_DIM || f == F_OFF) && v == 0) snprintf(buf, size, "Nunca");
    else if (f == F_DIM || f == F_OFF) {
        if (v < 60) snprintf(buf, size, "%u s", v);
        else snprintf(buf, size, "%u min", v / 60);
    } else snprintf(buf, size, "%u min", v);
}

/* Índice del valor actual (o del más cercano por debajo, si se guardó uno fuera de la lista). */
static int field_index(field_t f)
{
    const stepper_t *st = &s_steppers[f];
    uint16_t v = field_get(settings_get(), f);
    int idx = 0;
    for (int i = 0; i < st->count; i++) if (st->values[i] <= v) idx = i;
    return idx;
}

static void set_enabled(lv_obj_t *btn, bool on)
{
    if (on) lv_obj_remove_state(btn, LV_STATE_DISABLED);
    else lv_obj_add_state(btn, LV_STATE_DISABLED);
}

static void stepper_update(field_t f)
{
    stepper_t *st = &s_steppers[f];
    char buf[12];
    fmt_value(f, field_get(settings_get(), f), buf, sizeof(buf));
    lv_label_set_text(st->value_lbl, buf);
    int idx = field_index(f);
    set_enabled(st->minus, idx > 0);
    set_enabled(st->plus, idx < st->count - 1);
}

static void apply_pomodoro(void)
{
    const settings_t *s = settings_get();
    const pomodoro_config_t cfg = {
        .focus_duration_sec = s->focus_min * 60,
        .short_break_sec = s->short_break_min * 60,
        .long_break_sec = s->long_break_min * 60,
        .cycles_before_long_break = 4,
    };
    pomodoro_set_config(&cfg);
}

static void step_cb(lv_event_t *e)
{
    int code = (int)(intptr_t)lv_event_get_user_data(e);
    field_t f = (field_t)(code >> 1);
    int dir = (code & 1) ? 1 : -1;
    stepper_t *st = &s_steppers[f];
    int idx = field_index(f) + dir;
    if (idx < 0 || idx >= st->count) return;

    settings_t next = *settings_get();
    field_set(&next, f, st->values[idx]);
    // apagar nunca antes que atenuar
    if (next.off_after_s && next.dim_after_s && next.off_after_s <= next.dim_after_s) {
        if (f == F_DIM) next.off_after_s = 0;
        else next.dim_after_s = 0;
    }
    settings_set(&next);
    for (int i = 0; i < F_COUNT; i++) stepper_update(i);
    if (f >= F_FOCUS) apply_pomodoro();
}

static lv_obj_t *step_button(lv_obj_t *row, const char *icon, int code)
{
    lv_obj_t *btn = lv_obj_create(row);
    lv_obj_remove_style_all(btn);
    lv_obj_set_size(btn, 30, 30);
    lv_obj_set_style_radius(btn, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(btn, TH_COLOR_SURFACE_2, 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(btn, TH_COLOR_SEPARATOR, LV_STATE_PRESSED);
    lv_obj_set_style_opa(btn, LV_OPA_40, LV_STATE_DISABLED);
    lv_obj_set_ext_click_area(btn, 7);
    lv_obj_remove_flag(btn, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(btn, step_cb, LV_EVENT_CLICKED, (void *)(intptr_t)code);

    lv_obj_t *lbl = lv_label_create(btn);
    lv_obj_set_style_text_font(lbl, TH_FONT_ICON, 0);
    lv_obj_set_style_text_color(lbl, TH_COLOR_BLUE, 0);
    lv_label_set_text(lbl, icon);
    lv_obj_center(lbl);
    return btn;
}

/* Fila de lista sin feedback propio (los controles van dentro). */
static lv_obj_t *control_row(lv_obj_t *list, const char *icon, lv_color_t color, const char *text)
{
    lv_obj_t *row = ui_list_add_row(list, icon, color, text, NULL, UI_ROW_NONE);
    lv_obj_remove_flag(row, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_pad_column(row, 8, 0);
    return row;
}

static void add_stepper(lv_obj_t *list, field_t f, const char *icon, lv_color_t color, const char *text)
{
    stepper_t *st = &s_steppers[f];
    lv_obj_t *row = control_row(list, icon, color, text);
    st->minus = step_button(row, TH_ICON_MINUS, f << 1);
    st->value_lbl = lv_label_create(row);
    lv_obj_set_width(st->value_lbl, 58);
    lv_obj_set_style_text_align(st->value_lbl, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(st->value_lbl, TH_COLOR_TEXT_2, 0);
    st->plus = step_button(row, TH_ICON_PLUS, f << 1 | 1);
}

/* ---- Brillo y voltear ---- */

static void slider_cb(lv_event_t *e)
{
    int v = lv_slider_get_value(s_slider);
    if (lv_event_get_code(e) == LV_EVENT_VALUE_CHANGED) {
        BK_Light((uint8_t)v);            // vista previa mientras se arrastra
        return;
    }
    settings_t next = *settings_get();   // al soltar: se guarda
    next.brightness = (uint8_t)v;
    settings_set(&next);
    power_settings_changed();
}

static void flip_cb(lv_event_t *e)
{
    settings_t next = *settings_get();
    next.flip_to_pause = lv_obj_has_state(s_flip_sw, LV_STATE_CHECKED);
    settings_set(&next);
}

/* ---- Batería ---- */

static void update_battery(void)
{
    int mv, pct;
    power_battery(&mv, &pct);
    char buf[24];
    if (mv == 0) {
        ui_row_set_detail(s_battery_row, "Sin batería", TH_COLOR_TEXT_2);
        return;
    }
    snprintf(buf, sizeof(buf), "%d %% · %d,%02d V", pct, mv / 1000, (mv % 1000) / 10);
    ui_row_set_detail(s_battery_row, buf, pct < 20 ? TH_COLOR_ORANGE : TH_COLOR_TEXT_2);
}

/* ------------------------------------------------------------------ */

void scr_settings_open(void)
{
    const settings_t *s = settings_get();
    lv_slider_set_value(s_slider, s->brightness, LV_ANIM_OFF);
    if (s->flip_to_pause) lv_obj_add_state(s_flip_sw, LV_STATE_CHECKED);
    else lv_obj_remove_state(s_flip_sw, LV_STATE_CHECKED);
    for (int i = 0; i < F_COUNT; i++) stepper_update(i);
    update_battery();
    lv_obj_scroll_to_y(s_content, 0, LV_ANIM_OFF);
    nav_push(s_scr);
}

static void back_cb(lv_event_t *e)
{
    nav_back();
}

lv_obj_t *scr_settings_create(void)
{
    s_scr = lv_obj_create(NULL);
    lv_obj_remove_style_all(s_scr);
    lv_obj_add_style(s_scr, &th_style_screen, 0);
    lv_obj_remove_flag(s_scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(s_scr, LV_FLEX_FLOW_COLUMN);
    nav_register(s_scr);

    ui_nav_header_create(s_scr, "Hoy", "Ajustes", back_cb);

    s_content = lv_obj_create(s_scr);
    lv_obj_remove_style_all(s_content);
    lv_obj_set_width(s_content, LV_PCT(100));
    lv_obj_set_flex_grow(s_content, 1);
    lv_obj_set_style_pad_hor(s_content, TH_PAD_SCREEN, 0);
    lv_obj_set_style_pad_bottom(s_content, TH_PAD_SCREEN, 0);
    lv_obj_set_style_pad_row(s_content, 6, 0);
    lv_obj_set_flex_flow(s_content, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(s_content, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(s_content, LV_SCROLLBAR_MODE_ACTIVE);
    lv_obj_set_style_bg_color(s_content, TH_COLOR_TEXT_2, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(s_content, LV_OPA_50, LV_PART_SCROLLBAR);
    lv_obj_set_style_width(s_content, 3, LV_PART_SCROLLBAR);

    // Pantalla
    ui_section_header_create(s_content, "PANTALLA");
    lv_obj_t *list = ui_list_create(s_content);
    lv_obj_remove_flag(list, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *row = control_row(list, TH_ICON_SUN, TH_COLOR_YELLOW, "Brillo");
    s_slider = lv_slider_create(row);
    lv_obj_set_size(s_slider, 140, 6);
    lv_slider_set_range(s_slider, 10, 100);
    lv_obj_set_style_bg_color(s_slider, TH_COLOR_SURFACE_2, LV_PART_MAIN);
    lv_obj_set_style_bg_color(s_slider, TH_COLOR_BLUE, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(s_slider, TH_COLOR_TEXT, LV_PART_KNOB);
    lv_obj_set_style_pad_all(s_slider, 7, LV_PART_KNOB);
    lv_obj_set_ext_click_area(s_slider, 14);
    lv_obj_remove_flag(s_slider, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(s_slider, slider_cb, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(s_slider, slider_cb, LV_EVENT_RELEASED, NULL);

    add_stepper(list, F_DIM, TH_ICON_SUN_DIM, TH_COLOR_ORANGE, "Atenuar tras");
    add_stepper(list, F_OFF, TH_ICON_MONITOR, TH_COLOR_INDIGO, "Apagar tras");

    row = control_row(list, TH_ICON_FLIP, TH_COLOR_PURPLE, "Boca abajo pausa");
    s_flip_sw = lv_switch_create(row);
    lv_obj_set_size(s_flip_sw, 44, 26);
    lv_obj_set_style_bg_color(s_flip_sw, TH_COLOR_SURFACE_2, LV_PART_MAIN);
    lv_obj_set_style_bg_color(s_flip_sw, TH_COLOR_GREEN, LV_PART_INDICATOR | LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(s_flip_sw, TH_COLOR_TEXT, LV_PART_KNOB);
    lv_obj_remove_flag(s_flip_sw, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(s_flip_sw, flip_cb, LV_EVENT_VALUE_CHANGED, NULL);

    // Enfoque
    ui_section_header_create(s_content, "ENFOQUE");
    list = ui_list_create(s_content);
    lv_obj_remove_flag(list, LV_OBJ_FLAG_SCROLLABLE);
    add_stepper(list, F_FOCUS, TH_ICON_TIMER, TH_COLOR_PURPLE, "Enfoque");
    add_stepper(list, F_SHORT, TH_ICON_BREAK, TH_COLOR_GREEN, "Pausa corta");
    add_stepper(list, F_LONG, TH_ICON_BREAK, TH_COLOR_TEAL, "Pausa larga");

    // Dispositivo
    ui_section_header_create(s_content, "DISPOSITIVO");
    list = ui_list_create(s_content);
    lv_obj_remove_flag(list, LV_OBJ_FLAG_SCROLLABLE);
    s_battery_row = ui_list_add_row(list, TH_ICON_BATTERY_FULL, TH_COLOR_GREEN, "Batería", NULL, UI_ROW_NONE);
    lv_obj_remove_flag(s_battery_row, LV_OBJ_FLAG_CLICKABLE);
    return s_scr;
}
