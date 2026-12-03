#include "screens.h"
#include <string.h>
#include "theme.h"
#include "components/components.h"
#include "nav.h"

static lv_obj_t *s_scr;
static lv_obj_t *s_content;
static lv_obj_t *s_actions;
static char s_id[TASK_ID_LEN];
static task_t s_task;
static bool s_completing;               // ya se tocó "Hecha": ignorar más toques

static const char *const k_priority_names[] = { NULL, "Alta", "Media", "Baja" };

/* ------------------------------------------------------------------ */
/* Acciones                                                            */
/* ------------------------------------------------------------------ */

static void completed_cb(void)
{
    s_completing = false;
    if (nav_current() == s_scr) nav_back();
}

static void done_clicked_cb(lv_event_t *e)
{
    if (s_completing) return;
    s_completing = true;
    screens_complete_task(s_id, completed_cb);
}

static void focus_clicked_cb(lv_event_t *e)
{
    const char *focus_id = scr_focus_task_id();
    if (focus_id && strcmp(focus_id, s_id) == 0) scr_focus_open();
    else scr_focus_start(s_id);
}

static void snooze_clicked_cb(lv_event_t *e)
{
    reminder_ui_snooze(s_id);
}

/* Máx. 2 acciones: la principal (relleno) a la derecha */
static void build_actions(void)
{
    lv_obj_clean(s_actions);
    const char *focus_id = scr_focus_task_id();
    bool in_focus = focus_id && strcmp(focus_id, s_id) == 0;
    // "Usa Pomodoro" en Notion; las que tienen pomodoros estimados también cuentan
    bool is_focus_task = s_task.uses_pomodoro || s_task.pomodoros_est > 0;

    lv_obj_t *secondary, *primary;
    if (in_focus || is_focus_task) {
        secondary = ui_button_create(s_actions, UI_BUTTON_SECONDARY, TH_ICON_CHECK, "Hecha");
        ui_button_set_color(secondary, TH_COLOR_GREEN);
        lv_obj_add_event_cb(secondary, done_clicked_cb, LV_EVENT_CLICKED, NULL);
        primary = ui_button_create(s_actions, UI_BUTTON_PRIMARY,
                                   in_focus ? TH_ICON_TIMER : TH_ICON_PLAY,
                                   in_focus ? "Ver enfoque" : "Empezar");
        ui_button_set_color(primary, TH_COLOR_PURPLE);
        lv_obj_add_event_cb(primary, focus_clicked_cb, LV_EVENT_CLICKED, NULL);
    } else {
        secondary = ui_button_create(s_actions, UI_BUTTON_SECONDARY, TH_ICON_TIMER, "Enfocar");
        ui_button_set_color(secondary, TH_COLOR_PURPLE);
        lv_obj_add_event_cb(secondary, focus_clicked_cb, LV_EVENT_CLICKED, NULL);
        primary = ui_button_create(s_actions, UI_BUTTON_PRIMARY, TH_ICON_CHECK, "Hecha");
        ui_button_set_color(primary, TH_COLOR_GREEN);
        lv_obj_add_event_cb(primary, done_clicked_cb, LV_EVENT_CLICKED, NULL);
    }
    lv_obj_set_flex_grow(secondary, 1);
    lv_obj_set_flex_grow(primary, 1);
}

/* ------------------------------------------------------------------ */
/* Contenido                                                           */
/* ------------------------------------------------------------------ */

static void build_content(void)
{
    lv_obj_clean(s_content);
    const task_t *t = &s_task;

    lv_obj_t *title = lv_label_create(s_content);
    lv_label_set_text(title, t->title);
    lv_label_set_long_mode(title, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(title, LV_PCT(100));
    lv_obj_set_style_text_font(title, TH_FONT_TITLE, 0);
    lv_obj_set_style_text_color(title, TH_COLOR_TEXT, 0);
    lv_obj_set_style_pad_hor(title, 4, 0);

    lv_obj_t *chips = lv_obj_create(s_content);
    lv_obj_remove_style_all(chips);
    lv_obj_set_size(chips, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_hor(chips, 4, 0);
    lv_obj_set_style_pad_column(chips, 6, 0);
    lv_obj_set_style_pad_bottom(chips, 4, 0);
    lv_obj_set_flex_flow(chips, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_remove_flag(chips, LV_OBJ_FLAG_SCROLLABLE);
    ui_chip_create_category(chips, t->category);
    if (t->priority >= TASK_PRIORITY_HIGH && t->priority <= TASK_PRIORITY_LOW) {
        lv_color_t color = t->priority == TASK_PRIORITY_HIGH ? TH_COLOR_RED
                         : t->priority == TASK_PRIORITY_MEDIUM ? TH_COLOR_ORANGE : TH_COLOR_TEXT_2;
        ui_chip_create(chips, NULL, k_priority_names[t->priority], color);
    }

    lv_obj_t *list = ui_list_create(s_content);
    lv_obj_remove_flag(list, LV_OBJ_FLAG_SCROLLABLE);

    int now_min;
    uint32_t today = task_today(&now_min);
    char buf[48];
    fmt_due_long(t, today, now_min, buf, sizeof(buf));
    bool overdue = task_due_state(t, today, now_min) == TASK_DUE_OVERDUE;
    lv_obj_t *row = ui_list_add_row(list, TH_ICON_CALENDAR, overdue ? TH_COLOR_RED : TH_COLOR_BLUE,
                                    buf, NULL, UI_ROW_NONE);
    if (overdue) ui_row_set_detail(row, "Atrasada", TH_COLOR_RED);
    lv_obj_remove_flag(row, LV_OBJ_FLAG_CLICKABLE);

    if (t->pomodoros_est > 0) snprintf(buf, sizeof(buf), "%d de %d", t->pomodoros_done, t->pomodoros_est);
    else if (t->pomodoros_done > 0) snprintf(buf, sizeof(buf), "%d", t->pomodoros_done);
    else snprintf(buf, sizeof(buf), "Sin estimar");
    row = ui_list_add_row(list, TH_ICON_TIMER, TH_COLOR_PURPLE, "Pomodoros", buf, UI_ROW_NONE);
    lv_obj_remove_flag(row, LV_OBJ_FLAG_CLICKABLE);

    // Aviso: programado, pospuesto o sonando. Tocar la fila lo pospone.
    reminder_info_t info;
    if (reminders_get(t->id, &info)) {
        fmt_when(info.at, false, buf, sizeof(buf));
        row = ui_list_add_row(list, TH_ICON_ALARM, TH_COLOR_ORANGE,
                              info.ringing ? "Aviso sin atender" : info.snoozed ? "Pospuesta" : "Aviso",
                              NULL, UI_ROW_CHEVRON);
        ui_row_set_detail(row, buf, info.ringing ? TH_COLOR_RED : TH_COLOR_TEXT_2);
        lv_obj_add_event_cb(row, snooze_clicked_cb, LV_EVENT_CLICKED, NULL);
    }
}

static void rebuild(void)
{
    build_content();
    build_actions();
    lv_obj_scroll_to_y(s_content, 0, LV_ANIM_OFF);
}

void scr_detail_open(const char *task_id)
{
    if (!task_store_find(task_id, &s_task)) return;
    strlcpy(s_id, task_id, sizeof(s_id));
    s_completing = false;
    rebuild();
    nav_push(s_scr);
}

void scr_detail_refresh(void)
{
    if (!s_id[0] || s_completing) return;
    task_t fresh;
    if (!task_store_find(s_id, &fresh)) {
        // Completada o borrada (en Notion o en otra pantalla): fuera del detalle
        s_id[0] = '\0';
        if (nav_current() == s_scr) nav_back();
        return;
    }
    s_task = fresh;
    rebuild();
}

/* ------------------------------------------------------------------ */

static void back_cb(lv_event_t *e)
{
    nav_back();
}

lv_obj_t *scr_detail_create(void)
{
    s_scr = lv_obj_create(NULL);
    lv_obj_remove_style_all(s_scr);
    lv_obj_add_style(s_scr, &th_style_screen, 0);
    lv_obj_remove_flag(s_scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(s_scr, LV_FLEX_FLOW_COLUMN);
    nav_register(s_scr);

    lv_obj_t *header = ui_nav_header_create(s_scr, NULL, "Tarea", back_cb);
    ui_nav_header_add_action(header, TH_ICON_SNOOZE, snooze_clicked_cb, NULL);   // Posponer

    s_content = lv_obj_create(s_scr);
    lv_obj_remove_style_all(s_content);
    lv_obj_set_width(s_content, LV_PCT(100));
    lv_obj_set_flex_grow(s_content, 1);
    lv_obj_set_style_pad_hor(s_content, TH_PAD_SCREEN, 0);
    lv_obj_set_style_pad_row(s_content, 6, 0);
    lv_obj_set_flex_flow(s_content, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(s_content, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(s_content, LV_SCROLLBAR_MODE_ACTIVE);
    lv_obj_set_style_bg_color(s_content, TH_COLOR_TEXT_2, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(s_content, LV_OPA_50, LV_PART_SCROLLBAR);
    lv_obj_set_style_width(s_content, 3, LV_PART_SCROLLBAR);

    s_actions = lv_obj_create(s_scr);
    lv_obj_remove_style_all(s_actions);
    lv_obj_set_size(s_actions, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(s_actions, TH_PAD_SCREEN, 0);
    lv_obj_set_style_pad_top(s_actions, TH_GAP, 0);
    lv_obj_set_style_pad_column(s_actions, TH_GAP, 0);
    lv_obj_set_flex_flow(s_actions, LV_FLEX_FLOW_ROW);
    lv_obj_remove_flag(s_actions, LV_OBJ_FLAG_SCROLLABLE);
    return s_scr;
}
