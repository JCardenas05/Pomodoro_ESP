#include "screens.h"
#include <string.h>
#include "theme.h"
#include "components/components.h"
#include "nav.h"
#include "board.h"
#include "esp_log.h"

static const char *TAG = "SCR_FOCUS";

#define SCREEN_W     BOARD_LCD_H_RES
#define SCREEN_H     BOARD_LCD_V_RES
#define RING_D       168
#define RING_W       10
#define MAX_DOTS     8
#define DOT_D        10

static lv_obj_t *s_scr;
static lv_obj_t *s_ring;
static lv_obj_t *s_time_lbl;
static lv_obj_t *s_phase_lbl;
static lv_obj_t *s_task_lbl;
static lv_obj_t *s_chip;
static lv_obj_t *s_dots;
static lv_obj_t *s_toggle_btn;

/* Sesión: la tarea a la que se le cuentan los pomodoros */
static char s_id[TASK_ID_LEN];
static task_t s_task;                 // última copia conocida (sigue visible si se completa en Notion)
static int32_t s_last_permille;

const char *scr_focus_task_id(void)
{
    if (s_id[0] && pomodoro_get_state() != P_STATE_STOPPED) return s_id;
    return NULL;
}

bool scr_focus_is_running(void)
{
    return scr_focus_task_id() != NULL && pomodoro_get_state() == P_STATE_FOCUS;
}

/* ------------------------------------------------------------------ */
/* Actualización                                                       */
/* ------------------------------------------------------------------ */

static void build_dots(void)
{
    lv_obj_clean(s_dots);
    int est = s_task.pomodoros_est, done = s_task.pomodoros_done;
    int n = est > done ? est : done;
    if (n == 0) {
        lv_obj_t *lbl = lv_label_create(s_dots);
        lv_label_set_text(lbl, "Sin estimar");
        lv_obj_set_style_text_font(lbl, TH_FONT_CAPTION, 0);
        lv_obj_set_style_text_color(lbl, TH_COLOR_TEXT_2, 0);
        return;
    }
    if (n > MAX_DOTS) n = MAX_DOTS;
    for (int i = 0; i < n; i++) {
        lv_obj_t *dot = lv_obj_create(s_dots);
        lv_obj_remove_style_all(dot);
        lv_obj_set_size(dot, DOT_D, DOT_D);
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
        if (i < done) {
            lv_obj_set_style_bg_color(dot, TH_COLOR_PURPLE, 0);
            lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
        } else {
            lv_obj_set_style_border_width(dot, 2, 0);
            lv_obj_set_style_border_color(dot, TH_COLOR_TEXT_3, 0);
        }
    }
    lv_obj_t *lbl = lv_label_create(s_dots);
    lv_label_set_text_fmt(lbl, est ? "%d de %d" : "%d", done, est);
    lv_obj_set_style_text_font(lbl, TH_FONT_CAPTION, 0);
    lv_obj_set_style_text_color(lbl, TH_COLOR_TEXT_2, 0);
}

static void update_task_info(void)
{
    lv_label_set_text(s_task_lbl, s_task.title);
    ui_chip_set_category(s_chip, s_task.category);
    build_dots();
}

static void update_timer(void)
{
    pomodoro_state_t state = pomodoro_get_state();
    pomodoro_state_t phase = pomodoro_get_phase();
    bool paused = state == P_STATE_PAUSED;

    char time_str[8];
    pomodoro_get_time_str(time_str, sizeof(time_str));
    lv_label_set_text(s_time_lbl, time_str);

    const char *phase_text;
    lv_color_t color;
    switch (phase) {
    case P_STATE_SHORT_BREAK: phase_text = "Descanso";       color = TH_COLOR_GREEN;  break;
    case P_STATE_LONG_BREAK:  phase_text = "Descanso largo"; color = TH_COLOR_GREEN;  break;
    case P_STATE_FOCUS:       phase_text = "Enfoque";        color = TH_COLOR_PURPLE; break;
    default:                  phase_text = "Terminado";      color = TH_COLOR_TEXT_2; break;
    }
    if (paused) {
        phase_text = "En pausa";
        color = TH_COLOR_TEXT_2;
    }
    lv_label_set_text(s_phase_lbl, phase_text);
    lv_obj_set_style_text_color(s_phase_lbl, color, 0);
    ui_ring_set_color(s_ring, color);

    int32_t permille = (int32_t)(pomodoro_get_progress() * 10.0f);
    ui_ring_set_progress(s_ring, permille, permille > s_last_permille);   // sin animar al reiniciar
    s_last_permille = permille;

    lv_obj_t *icon = lv_obj_get_child(s_toggle_btn, 0);
    lv_label_set_text(icon, paused ? TH_ICON_PLAY : TH_ICON_PAUSE);
}

void scr_focus_tick(void)
{
    if (s_id[0]) update_timer();
}

void scr_focus_refresh(void)
{
    if (!s_id[0]) return;
    task_t fresh;
    if (task_store_find(s_id, &fresh)) {
        s_task = fresh;
        update_task_info();
    }
}

void scr_focus_interval_end(pomodoro_state_t next)
{
    if (!s_id[0]) return;
    if (next == P_STATE_SHORT_BREAK || next == P_STATE_LONG_BREAK) {
        ESP_LOGI(TAG, "Pomodoro completado");
        task_store_add_pomodoro(s_id);           // el store avisa y scr_focus_refresh pinta los puntos
        ui_toast_show(TH_ICON_BREAK, TH_COLOR_GREEN,
                      next == P_STATE_LONG_BREAK ? "Pomodoro hecho · descanso largo"
                                                 : "Pomodoro hecho · toca descansar");
    } else if (next == P_STATE_FOCUS) {
        ui_toast_show(TH_ICON_TIMER, TH_COLOR_PURPLE, "Fin del descanso · a enfocarse");
    }
    s_last_permille = 0;
    update_timer();
}

/* ------------------------------------------------------------------ */
/* Acciones                                                            */
/* ------------------------------------------------------------------ */

void scr_focus_open(void)
{
    if (!scr_focus_task_id()) return;
    scr_focus_refresh();
    update_timer();
    nav_push(s_scr);
}

void scr_focus_start(const char *task_id)
{
    if (!task_store_find(task_id, &s_task)) return;
    if (scr_focus_task_id()) pomodoro_reset();   // una sola sesión a la vez
    strlcpy(s_id, task_id, sizeof(s_id));
    s_last_permille = 0;
    ui_ring_set_progress(s_ring, 0, false);
    pomodoro_start();
    ESP_LOGI(TAG, "Enfoque en: %s", s_task.title);
    update_task_info();
    update_timer();
    nav_push(s_scr);
}

static void toggle_cb(lv_event_t *e)
{
    pomodoro_state_t state = pomodoro_get_state();
    if (state == P_STATE_PAUSED) pomodoro_resume();
    else if (state != P_STATE_STOPPED) pomodoro_pause();
    update_timer();
}

static void stop_cb(lv_event_t *e)
{
    pomodoro_reset();
    s_id[0] = '\0';
    ui_toast_show(TH_ICON_STOP, TH_COLOR_TEXT_2, "Enfoque terminado");
    nav_back();
}

static void back_cb(lv_event_t *e)
{
    nav_back();                                  // la sesión sigue: "Ahora" la muestra en Hoy
}

/* ------------------------------------------------------------------ */

lv_obj_t *scr_focus_create(void)
{
    s_scr = lv_obj_create(NULL);
    lv_obj_remove_style_all(s_scr);
    lv_obj_add_style(s_scr, &th_style_screen, 0);
    lv_obj_remove_flag(s_scr, LV_OBJ_FLAG_SCROLLABLE);
    nav_register(s_scr);

    ui_nav_header_create(s_scr, NULL, "Enfoque", back_cb);

    // Anillo con el tiempo; tocarlo pausa o reanuda
    int32_t area_y = TH_NAV_HEIGHT;
    int32_t area_h = SCREEN_H - TH_NAV_HEIGHT;
    s_ring = ui_ring_create(s_scr, RING_D, RING_W, TH_COLOR_PURPLE);
    lv_obj_set_pos(s_ring, TH_PAD_SCREEN, area_y + (area_h - RING_D) / 2 - 4);
    lv_obj_add_flag(s_ring, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_ring, toggle_cb, LV_EVENT_CLICKED, NULL);

    s_time_lbl = lv_label_create(s_ring);
    lv_obj_set_style_text_font(s_time_lbl, TH_FONT_TIMER, 0);
    lv_obj_set_style_text_color(s_time_lbl, TH_COLOR_TEXT, 0);
    lv_label_set_text(s_time_lbl, "00:00");
    lv_obj_align(s_time_lbl, LV_ALIGN_CENTER, 0, -8);

    s_phase_lbl = lv_label_create(s_ring);
    lv_obj_set_style_text_font(s_phase_lbl, TH_FONT_CAPTION, 0);
    lv_obj_align(s_phase_lbl, LV_ALIGN_CENTER, 0, 26);

    // Columna derecha: tarea, categoría, pomodoros y acciones
    int32_t col_x = TH_PAD_SCREEN + RING_D + 12;
    lv_obj_t *col = lv_obj_create(s_scr);
    lv_obj_remove_style_all(col);
    lv_obj_set_pos(col, col_x, area_y + 8);
    lv_obj_set_size(col, SCREEN_W - col_x - TH_PAD_SCREEN, area_h - 8 - TH_PAD_SCREEN);
    lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(col, TH_GAP, 0);
    lv_obj_remove_flag(col, LV_OBJ_FLAG_SCROLLABLE);

    s_task_lbl = lv_label_create(col);
    lv_label_set_long_mode(s_task_lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_size(s_task_lbl, LV_PCT(100), 3 * lv_font_get_line_height(TH_FONT_HEADLINE));
    lv_obj_set_style_text_font(s_task_lbl, TH_FONT_HEADLINE, 0);
    lv_obj_set_style_text_color(s_task_lbl, TH_COLOR_TEXT, 0);

    s_chip = ui_chip_create_category(col, 0);

    s_dots = lv_obj_create(col);
    lv_obj_remove_style_all(s_dots);
    lv_obj_set_size(s_dots, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_column(s_dots, 5, 0);
    lv_obj_set_style_pad_row(s_dots, 5, 0);
    lv_obj_set_flex_flow(s_dots, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(s_dots, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_remove_flag(s_dots, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *spacer = lv_obj_create(col);
    lv_obj_remove_style_all(spacer);
    lv_obj_set_width(spacer, 1);
    lv_obj_set_flex_grow(spacer, 1);

    lv_obj_t *buttons = lv_obj_create(col);
    lv_obj_remove_style_all(buttons);
    lv_obj_set_size(buttons, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_column(buttons, TH_GAP, 0);
    lv_obj_set_flex_flow(buttons, LV_FLEX_FLOW_ROW);
    lv_obj_remove_flag(buttons, LV_OBJ_FLAG_SCROLLABLE);

    s_toggle_btn = ui_button_create(buttons, UI_BUTTON_PRIMARY, TH_ICON_PAUSE, NULL);
    ui_button_set_color(s_toggle_btn, TH_COLOR_PURPLE);
    lv_obj_set_flex_grow(s_toggle_btn, 1);
    lv_obj_add_event_cb(s_toggle_btn, toggle_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *stop = ui_button_create(buttons, UI_BUTTON_SECONDARY, TH_ICON_STOP, NULL);
    ui_button_set_color(stop, TH_COLOR_TEXT_2);
    lv_obj_set_flex_grow(stop, 1);
    lv_obj_add_event_cb(stop, stop_cb, LV_EVENT_CLICKED, NULL);
    return s_scr;
}
