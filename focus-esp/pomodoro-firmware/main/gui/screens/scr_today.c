#include "screens.h"
#include "system/weather.h"
#include <string.h>
#include <time.h>
#include "theme.h"
#include "components/components.h"
#include "nav.h"
#include "board.h"

#define SCREEN_W        BOARD_LCD_H_RES
#define SCREEN_H        BOARD_LCD_V_RES
#define TODAY_MAX_ROWS  5          // las más urgentes; el resto en "Todas las tareas"
#define NOW_Y           30
#define LIST_Y          (NOW_Y + 68)

static lv_obj_t *s_scr;
static lv_obj_t *s_time_lbl;             // dentro del notch: "10:42 · jue 3 dic"
static lv_obj_t *s_weather;              // termómetro + temperatura (arriba a la izquierda)
static lv_obj_t *s_weather_lbl;
static lv_obj_t *s_wifi_lbl;
static lv_obj_t *s_bat_icon;
static lv_obj_t *s_bat_lbl;
static lv_obj_t *s_bell;                  // avisos sin atender: icono + número
static int s_bell_count = -1;

static lv_obj_t *s_now_card;
static lv_obj_t *s_now_caption;
static lv_obj_t *s_now_accent;
static lv_obj_t *s_now_title;
static lv_obj_t *s_now_chip;

static lv_obj_t *s_list;

static task_t s_tasks[STORE_MAX_TASKS];   // pendientes, en el orden mostrado
static int s_count;
static bool s_synced;                     // ya hubo datos (caché o servidor)
static uint32_t s_list_day;               // día con el que se calcularon los detalles
static bool s_focus_shown;                // la tarjeta muestra una sesión de enfoque

/* ------------------------------------------------------------------ */
/* Barra de estado                                                     */
/* ------------------------------------------------------------------ */

static void anim_opa_cb(void *obj, int32_t v)
{
    lv_obj_set_style_opa(obj, (lv_opa_t)v, 0);
}

void scr_today_set_wifi_icon(const char *icon, lv_color_t color, bool pulse)
{
    lv_anim_delete(s_wifi_lbl, anim_opa_cb);
    lv_obj_set_style_opa(s_wifi_lbl, LV_OPA_COVER, 0);
    lv_label_set_text(s_wifi_lbl, icon);
    lv_obj_set_style_text_color(s_wifi_lbl, color, 0);
    if (!pulse) return;

    lv_anim_t a;                                // pulso suave mientras conecta
    lv_anim_init(&a);
    lv_anim_set_var(&a, s_wifi_lbl);
    lv_anim_set_exec_cb(&a, anim_opa_cb);
    lv_anim_set_values(&a, LV_OPA_30, LV_OPA_COVER);
    lv_anim_set_duration(&a, 700);
    lv_anim_set_playback_duration(&a, 700);
    lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_in_out);
    lv_anim_start(&a);
}

void scr_today_update_weather(void)
{
    float temp;
    if (!weather_get(&temp, NULL)) {
        lv_obj_add_flag(s_weather, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    int t = (int)(temp + (temp >= 0 ? 0.5f : -0.5f));
    lv_color_t color = t >= 32 ? TH_COLOR_RED : t >= 27 ? TH_COLOR_ORANGE
                     : t >= 18 ? TH_COLOR_YELLOW : TH_COLOR_TEAL;
    lv_obj_set_style_text_color(lv_obj_get_child(s_weather, 0), color, 0);
    lv_label_set_text_fmt(s_weather_lbl, "%d°", t);
    if (lv_obj_has_flag(s_weather, LV_OBJ_FLAG_HIDDEN)) {
        lv_obj_remove_flag(s_weather, LV_OBJ_FLAG_HIDDEN);
        th_anim_fade_in_up(s_weather, 0);
    }
}

void scr_today_set_battery(int mv, int percent)
{
    if (mv == 0) {
        lv_obj_add_flag(s_bat_icon, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_bat_lbl, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    const char *icon = percent >= 70 ? TH_ICON_BATTERY_FULL
                     : percent >= 35 ? TH_ICON_BATTERY_MEDIUM
                     : percent >= 10 ? TH_ICON_BATTERY_LOW : TH_ICON_BATTERY_WARNING;
    lv_color_t color = percent < 10 ? TH_COLOR_RED : percent < 20 ? TH_COLOR_ORANGE : TH_COLOR_TEXT;
    lv_label_set_text(s_bat_icon, icon);
    lv_obj_set_style_text_color(s_bat_icon, color, 0);
    lv_label_set_text_fmt(s_bat_lbl, "%d %%", percent);
    lv_obj_remove_flag(s_bat_icon, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(s_bat_lbl, LV_OBJ_FLAG_HIDDEN);
}

static void status_clicked_cb(lv_event_t *e)
{
    scr_settings_open();
}

/* ------------------------------------------------------------------ */
/* Tarjeta "Ahora": la sesión de enfoque, o la tarea más urgente       */
/* ------------------------------------------------------------------ */

static void focus_chip_update(void)
{
    char time_str[8];
    pomodoro_get_time_str(time_str, sizeof(time_str));
    pomodoro_state_t state = pomodoro_get_state();
    pomodoro_state_t phase = pomodoro_get_phase();
    bool brk = (phase == P_STATE_SHORT_BREAK || phase == P_STATE_LONG_BREAK);
    if (state == P_STATE_PAUSED) {
        ui_chip_set(s_now_chip, TH_ICON_PAUSE, time_str, TH_COLOR_TEXT_2);
    } else {
        ui_chip_set(s_now_chip, brk ? TH_ICON_BREAK : TH_ICON_TIMER, time_str,
                    brk ? TH_COLOR_GREEN : TH_COLOR_PURPLE);
    }
}

static void update_now_card(bool animate)
{
    const char *focus_id = scr_focus_task_id();
    task_t focus_task;
    s_focus_shown = focus_id && task_store_find(focus_id, &focus_task);

    if (s_focus_shown) {
        lv_label_set_text(s_now_caption, "EN ENFOQUE");
        lv_label_set_text(s_now_title, focus_task.title);
        lv_obj_set_style_bg_color(s_now_accent, TH_COLOR_PURPLE, 0);
        focus_chip_update();
        lv_obj_remove_flag(s_now_chip, LV_OBJ_FLAG_HIDDEN);
    } else if (s_count == 0) {
        lv_label_set_text(s_now_caption, "AHORA");
        lv_label_set_text(s_now_title, s_synced ? "Sin pendientes" : "Sincronizando…");
        lv_obj_set_style_bg_color(s_now_accent, s_synced ? TH_COLOR_GREEN : TH_COLOR_TEXT_3, 0);
        lv_obj_add_flag(s_now_chip, LV_OBJ_FLAG_HIDDEN);
    } else {
        const task_t *t = &s_tasks[0];
        lv_label_set_text(s_now_caption, "AHORA");
        lv_label_set_text(s_now_title, t->title);
        lv_obj_set_style_bg_color(s_now_accent, theme_category(t->category)->color, 0);
        ui_chip_set_category(s_now_chip, t->category);
        lv_obj_remove_flag(s_now_chip, LV_OBJ_FLAG_HIDDEN);
    }
    if (animate) {
        th_anim_fade_in_up(s_now_title, 0);
        th_anim_fade_in_up(s_now_chip, 40);
    }
}

static void now_card_clicked_cb(lv_event_t *e)
{
    if (s_focus_shown) scr_focus_open();
    else if (s_count > 0) scr_detail_open(s_tasks[0].id);
}

static void create_now_card(void)
{
    s_now_card = ui_card_create(s_scr);
    lv_obj_set_style_pad_all(s_now_card, 0, 0);     // posiciones absolutas dentro
    lv_obj_set_size(s_now_card, SCREEN_W - 2 * TH_PAD_SCREEN, 60);
    lv_obj_set_pos(s_now_card, TH_PAD_SCREEN, NOW_Y);
    th_make_pressable(s_now_card);
    lv_obj_add_event_cb(s_now_card, now_card_clicked_cb, LV_EVENT_CLICKED, NULL);

    s_now_accent = lv_obj_create(s_now_card);
    lv_obj_remove_style_all(s_now_accent);
    lv_obj_set_size(s_now_accent, 4, 36);
    lv_obj_set_style_radius(s_now_accent, 2, 0);
    lv_obj_set_style_bg_opa(s_now_accent, LV_OPA_COVER, 0);
    lv_obj_align(s_now_accent, LV_ALIGN_LEFT_MID, TH_PAD_CARD, 0);

    s_now_caption = ui_section_header_create(s_now_card, "AHORA");
    lv_obj_set_style_pad_left(s_now_caption, 0, 0);
    lv_obj_set_pos(s_now_caption, 26, 10);

    s_now_title = lv_label_create(s_now_card);
    lv_label_set_long_mode(s_now_title, LV_LABEL_LONG_DOT);
    lv_obj_set_width(s_now_title, 170);
    lv_obj_set_style_text_font(s_now_title, TH_FONT_HEADLINE, 0);
    lv_obj_set_style_text_color(s_now_title, TH_COLOR_TEXT, 0);
    lv_obj_set_pos(s_now_title, 26, 28);

    s_now_chip = ui_chip_create_category(s_now_card, 0);
    lv_obj_align(s_now_chip, LV_ALIGN_RIGHT_MID, -TH_PAD_CARD, 0);
}

/* ------------------------------------------------------------------ */
/* Lista                                                               */
/* ------------------------------------------------------------------ */

static void row_clicked_cb(lv_event_t *e)
{
    int index = (int)(intptr_t)lv_event_get_user_data(e);
    if (index >= 0 && index < s_count) scr_detail_open(s_tasks[index].id);
}

static void all_clicked_cb(lv_event_t *e)
{
    scr_tasks_open();
}

static void show_list_state(bool loading, const char *text)
{
    lv_obj_clean(s_list);
    lv_obj_t *state = lv_obj_create(s_list);
    lv_obj_remove_style_all(state);
    lv_obj_set_size(state, LV_PCT(100), lv_obj_get_content_height(s_list));
    lv_obj_set_flex_flow(state, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(state, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(state, 10, 0);

    if (loading) {
        lv_obj_t *spinner = lv_spinner_create(state);
        lv_obj_set_size(spinner, 20, 20);
        lv_obj_set_style_arc_width(spinner, 3, LV_PART_MAIN);
        lv_obj_set_style_arc_width(spinner, 3, LV_PART_INDICATOR);
        lv_obj_set_style_arc_color(spinner, TH_COLOR_SURFACE_2, LV_PART_MAIN);
        lv_obj_set_style_arc_color(spinner, TH_COLOR_BLUE, LV_PART_INDICATOR);
    } else {
        lv_obj_t *icon = lv_label_create(state);
        lv_label_set_text(icon, TH_ICON_CHECK_CIRCLE);
        lv_obj_set_style_text_font(icon, TH_FONT_ICON_MD, 0);
        lv_obj_set_style_text_color(icon, TH_COLOR_GREEN, 0);
    }
    lv_obj_t *label = lv_label_create(state);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_color(label, TH_COLOR_TEXT_2, 0);
}

static void rebuild_list(bool animate)
{
    int now_min;
    s_list_day = task_today(&now_min);

    if (s_count == 0) {
        show_list_state(false, "Nada pendiente");
        return;
    }
    lv_obj_clean(s_list);
    int shown = s_count < TODAY_MAX_ROWS ? s_count : TODAY_MAX_ROWS;
    for (int i = 0; i < shown; i++) {
        const task_t *t = &s_tasks[i];
        const th_category_t *cat = theme_category(t->category);
        lv_obj_t *row = ui_list_add_row(s_list, cat->icon, cat->color, t->title, NULL, UI_ROW_NONE);
        char buf[16];
        lv_color_t color;
        const char *detail = fmt_due_short(t, s_list_day, now_min, buf, sizeof(buf), &color);
        if (detail) ui_row_set_detail(row, detail, color);
        lv_obj_add_event_cb(row, row_clicked_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        if (animate && i < 3) th_anim_fade_in_up(row, i * 40);   // escalonado solo en las visibles
    }

    char count[8];
    snprintf(count, sizeof(count), "%d", s_count);
    lv_obj_t *all = ui_list_add_row(s_list, TH_ICON_LIST, TH_COLOR_BLUE, "Todas las tareas", count,
                                    UI_ROW_CHEVRON);
    lv_obj_add_event_cb(all, all_clicked_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_scroll_to_y(s_list, 0, LV_ANIM_OFF);
}

void scr_today_refresh(bool animate)
{
    static task_t fresh[STORE_MAX_TASKS];     // static: ~2 KB, fuera de la pila
    int count = task_store_get_pending(fresh, STORE_MAX_TASKS);

    bool same = s_synced && s_list_day == task_today(NULL) && count == s_count &&
                memcmp(fresh, s_tasks, count * sizeof(task_t)) == 0;
    if (!same) {
        memcpy(s_tasks, fresh, count * sizeof(task_t));
        s_count = count;
        s_synced = true;
        rebuild_list(animate);
    }
    update_now_card(animate && !same);
}

static void bell_clicked_cb(lv_event_t *e)
{
    reminder_ui_show_pending();
}

static void update_bell(void)
{
    int n = reminders_pending_count();
    if (n == s_bell_count) return;
    s_bell_count = n;
    if (n == 0) {
        lv_obj_add_flag(s_bell, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    lv_label_set_text_fmt(s_bell, TH_ICON_BELL " %d", n);
    lv_obj_remove_flag(s_bell, LV_OBJ_FLAG_HIDDEN);
    th_anim_fade_in_up(s_bell, 0);
}

void scr_today_tick(void)
{
    update_bell();

    time_t now = time(NULL);
    struct tm tm_now;
    localtime_r(&now, &tm_now);
    static const char *const wdays[7] = { "dom", "lun", "mar", "mié", "jue", "vie", "sáb" };
    if (tm_now.tm_year + 1900 < 2024) {           // aún sin hora de internet
        lv_label_set_text(s_time_lbl, "--:--");
    } else {
        lv_label_set_text_fmt(s_time_lbl, "%d:%02d  ·  %s %d %s", tm_now.tm_hour, tm_now.tm_min,
                              wdays[tm_now.tm_wday], tm_now.tm_mday, g_months_short[tm_now.tm_mon]);
    }
    if ((tm_now.tm_sec % 30) == 0) scr_today_update_weather();   // se oculta si quedó vieja

    // Llegó la hora por SNTP o cambió el día: el orden y "Hoy"/"Atrasada" cambian
    if (s_synced && task_today(NULL) != s_list_day) scr_today_refresh(false);

    // La sesión de enfoque empezó o terminó, o corre su tiempo
    const char *focus_id = scr_focus_task_id();
    bool focus = focus_id && task_store_find(focus_id, NULL);
    if (focus != s_focus_shown) update_now_card(true);
    else if (focus) focus_chip_update();
}

/* ------------------------------------------------------------------ */

static void gesture_cb(lv_event_t *e)
{
    lv_indev_t *indev = lv_indev_active();
    if (indev && lv_indev_get_gesture_dir(indev) == LV_DIR_LEFT) {
        lv_indev_wait_release(indev);
        scr_tasks_open();
    }
}

lv_obj_t *scr_today_create(void)
{
    s_scr = lv_obj_create(NULL);
    lv_obj_remove_style_all(s_scr);
    lv_obj_add_style(s_scr, &th_style_screen, 0);
    lv_obj_remove_flag(s_scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(s_scr, gesture_cb, LV_EVENT_GESTURE, NULL);

    // Barra de estado
    // Notch centrado: hora y fecha corta (las esquinas de arriba quedan fuera de la pantalla)
    lv_obj_t *notch = lv_obj_create(s_scr);
    lv_obj_remove_style_all(notch);
    lv_obj_set_size(notch, LV_SIZE_CONTENT, 38);
    lv_obj_set_style_bg_color(notch, TH_COLOR_SURFACE, 0);
    lv_obj_set_style_bg_opa(notch, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(notch, 13, 0);
    lv_obj_set_style_pad_hor(notch, 14, 0);
    lv_obj_set_style_pad_bottom(notch, 4, 0);
    lv_obj_remove_flag(notch, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_align(notch, LV_ALIGN_TOP_MID, 0, -14);
    s_time_lbl = lv_label_create(notch);
    lv_obj_set_style_text_font(s_time_lbl, TH_FONT_CAPTION, 0);
    lv_obj_set_style_text_color(s_time_lbl, TH_COLOR_TEXT, 0);
    lv_obj_align(s_time_lbl, LV_ALIGN_BOTTOM_MID, 0, 0);

    // Izquierda: temperatura de la ciudad
    s_weather = lv_obj_create(s_scr);
    lv_obj_remove_style_all(s_weather);
    lv_obj_set_size(s_weather, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(s_weather, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(s_weather, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(s_weather, 3, 0);
    lv_obj_remove_flag(s_weather, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_weather, LV_OBJ_FLAG_HIDDEN);
    lv_obj_align(s_weather, LV_ALIGN_TOP_LEFT, 14, 3);
    lv_obj_t *thermo = lv_label_create(s_weather);
    lv_obj_set_style_text_font(thermo, TH_FONT_ICON, 0);
    lv_label_set_text(thermo, TH_ICON_THERMOMETER);
    s_weather_lbl = lv_label_create(s_weather);
    lv_obj_set_style_text_font(s_weather_lbl, TH_FONT_BODY, 0);

    // Derecha: avisos sin atender, y batería + WiFi + ajustes (toque = Ajustes)
    lv_obj_t *status = lv_obj_create(s_scr);
    lv_obj_remove_style_all(status);
    lv_obj_set_size(status, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(status, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(status, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(status, 14, 0);
    lv_obj_remove_flag(status, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_align(status, LV_ALIGN_TOP_RIGHT, -14, 3);

    s_bell = lv_label_create(status);
    lv_obj_set_style_text_font(s_bell, TH_FONT_CAPTION, 0);
    lv_obj_set_style_text_color(s_bell, TH_COLOR_ORANGE, 0);
    lv_obj_set_style_opa(s_bell, LV_OPA_50, LV_STATE_PRESSED);
    lv_obj_set_ext_click_area(s_bell, 12);
    lv_obj_add_flag(s_bell, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(s_bell, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_event_cb(s_bell, bell_clicked_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *sys = lv_obj_create(status);
    lv_obj_remove_style_all(sys);
    lv_obj_set_size(sys, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(sys, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(sys, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(sys, 6, 0);
    lv_obj_set_style_opa(sys, LV_OPA_50, LV_STATE_PRESSED);
    lv_obj_set_ext_click_area(sys, 12);
    lv_obj_remove_flag(sys, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(sys, status_clicked_cb, LV_EVENT_CLICKED, NULL);

    s_bat_lbl = lv_label_create(sys);
    lv_obj_set_style_text_font(s_bat_lbl, TH_FONT_CAPTION, 0);
    lv_obj_add_flag(s_bat_lbl, LV_OBJ_FLAG_HIDDEN);
    s_bat_icon = lv_label_create(sys);
    lv_obj_set_style_text_font(s_bat_icon, TH_FONT_ICON, 0);
    lv_obj_add_flag(s_bat_icon, LV_OBJ_FLAG_HIDDEN);

    s_wifi_lbl = lv_label_create(sys);
    lv_obj_set_style_text_font(s_wifi_lbl, TH_FONT_ICON, 0);
    lv_label_set_text(s_wifi_lbl, TH_ICON_WIFI);

    lv_obj_t *gear = lv_label_create(sys);
    lv_obj_set_style_text_font(gear, TH_FONT_ICON, 0);
    lv_obj_set_style_text_color(gear, TH_COLOR_TEXT_2, 0);
    lv_label_set_text(gear, TH_ICON_SETTINGS);

    create_now_card();

    // Lista agrupada: alto fijo, scroll vertical
    s_list = ui_list_create(s_scr);
    lv_obj_set_pos(s_list, TH_PAD_SCREEN, LIST_Y);
    lv_obj_set_size(s_list, SCREEN_W - 2 * TH_PAD_SCREEN, SCREEN_H - LIST_Y - TH_PAD_SCREEN);

    lv_obj_update_layout(s_scr);
    show_list_state(true, "Sincronizando…");
    update_now_card(false);
    scr_today_tick();

    // Entrada escalonada
    th_anim_fade_in_up(s_now_card, 0);
    th_anim_fade_in_up(s_list, 80);
    return s_scr;
}
