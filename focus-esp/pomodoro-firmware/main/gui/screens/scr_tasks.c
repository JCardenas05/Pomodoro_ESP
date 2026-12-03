#include "screens.h"
#include <string.h>
#include "theme.h"
#include "components/components.h"
#include "nav.h"
#include "esp_log.h"

static const char *TAG = "SCR_TASKS";

typedef enum { GROUP_OVERDUE, GROUP_TODAY, GROUP_UPCOMING, GROUP_NO_DATE, GROUP_COUNT } group_t;

static const char *const k_group_titles[GROUP_COUNT] = { "ATRASADAS", "HOY", "PRÓXIMAS", "SIN FECHA" };

static lv_obj_t *s_scr;
static lv_obj_t *s_content;               // columna con scroll
static task_t s_tasks[STORE_MAX_TASKS];
static int s_count = -1;                  // -1: aún no construida

static group_t group_of(const task_t *t, uint32_t today, int now_min)
{
    switch (task_due_state(t, today, now_min)) {
    case TASK_DUE_OVERDUE:  return GROUP_OVERDUE;
    case TASK_DUE_TODAY:    return GROUP_TODAY;
    case TASK_DUE_TOMORROW:
    case TASK_DUE_LATER:    return GROUP_UPCOMING;
    default:                return t->due_date ? GROUP_UPCOMING : GROUP_NO_DATE;   // sin hora real aún
    }
}

/* Detalle de la fila dentro de su grupo (el grupo ya dice si es hoy o atrasada) */
static const char *row_detail(const task_t *t, group_t g, char *buf, size_t size, lv_color_t *color)
{
    switch (g) {
    case GROUP_OVERDUE:
        *color = TH_COLOR_RED;
        snprintf(buf, size, "%d %s", (int)(t->due_date % 100), g_months_short[t->due_date / 100 % 100 - 1]);
        return buf;
    case GROUP_TODAY:
        if (t->due_minutes < 0) break;
        *color = TH_COLOR_ORANGE;
        snprintf(buf, size, "%d:%02d", t->due_minutes / 60, t->due_minutes % 60);
        return buf;
    case GROUP_UPCOMING: {
        int now_min;
        return fmt_due_short(t, task_today(&now_min), now_min, buf, size, color);
    }
    default:
        break;
    }
    if (t->priority == TASK_PRIORITY_HIGH) {
        *color = TH_COLOR_RED;
        return "Alta";
    }
    return NULL;
}

/* ------------------------------------------------------------------ */

static void row_clicked_cb(lv_event_t *e)
{
    int index = (int)(intptr_t)lv_event_get_user_data(e);
    if (index >= 0 && index < s_count) scr_detail_open(s_tasks[index].id);
}

static void row_swiped_cb(lv_obj_t *row, void *user_data)
{
    int index = (int)(intptr_t)user_data;
    if (index < 0 || index >= s_count) return;
    const char *id = s_tasks[index].id;
    if (scr_focus_task_id() && strcmp(scr_focus_task_id(), id) == 0) pomodoro_reset();
    if (task_store_complete(id) == ESP_OK) {
        ui_toast_show(TH_ICON_CHECK_CIRCLE, TH_COLOR_GREEN, "Tarea completada");
    } else {
        ESP_LOGW(TAG, "No se pudo completar %s", id);
        s_count = -1;                        // reconstruir para devolver la fila plegada
        scr_tasks_refresh();
    }
    // El store avisa y la lista se reconstruye con gui_tasks_changed
}

static void build_empty(void)
{
    lv_obj_t *box = lv_obj_create(s_content);
    lv_obj_remove_style_all(box);
    lv_obj_set_size(box, LV_PCT(100), 140);
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(box, TH_GAP, 0);

    lv_obj_t *icon = lv_label_create(box);
    lv_label_set_text(icon, TH_ICON_CHECK_CIRCLE);
    lv_obj_set_style_text_font(icon, TH_FONT_ICON_LG, 0);
    lv_obj_set_style_text_color(icon, TH_COLOR_GREEN, 0);
    lv_obj_t *label = lv_label_create(box);
    lv_label_set_text(label, "Todo al día");
    lv_obj_set_style_text_font(label, TH_FONT_HEADLINE, 0);
    lv_obj_set_style_text_color(label, TH_COLOR_TEXT_2, 0);
}

static void rebuild(void)
{
    lv_obj_clean(s_content);
    if (s_count == 0) {
        build_empty();
        return;
    }

    int now_min;
    uint32_t today = task_today(&now_min);
    for (int g = 0; g < GROUP_COUNT; g++) {
        lv_obj_t *list = NULL;
        for (int i = 0; i < s_count; i++) {
            const task_t *t = &s_tasks[i];
            if (group_of(t, today, now_min) != (group_t)g) continue;
            if (!list) {
                lv_obj_t *header = ui_section_header_create(s_content, k_group_titles[g]);
                lv_obj_set_style_pad_top(header, TH_GAP, 0);
                if (g == GROUP_OVERDUE) lv_obj_set_style_text_color(header, TH_COLOR_RED, 0);
                list = ui_list_create(s_content);
                lv_obj_remove_flag(list, LV_OBJ_FLAG_SCROLLABLE);   // la pantalla ya hace scroll
            }
            const th_category_t *cat = theme_category(t->category);
            char buf[16];
            lv_color_t color = TH_COLOR_TEXT_2;
            const char *detail = row_detail(t, (group_t)g, buf, sizeof(buf), &color);
            lv_obj_t *row = ui_list_add_row(list, cat->icon, cat->color, t->title, NULL, UI_ROW_CHEVRON);
            if (detail) ui_row_set_detail(row, detail, color);
            lv_obj_add_event_cb(row, row_clicked_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
            ui_row_enable_swipe(row, TH_ICON_CHECK, TH_COLOR_GREEN, row_swiped_cb, (void *)(intptr_t)i);
        }
    }

    lv_obj_t *hint = lv_label_create(s_content);
    lv_label_set_text(hint, "Desliza una tarea a la izquierda para completarla");
    lv_label_set_long_mode(hint, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(hint, LV_PCT(100));
    lv_obj_set_style_text_align(hint, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(hint, TH_FONT_CAPTION, 0);
    lv_obj_set_style_text_color(hint, TH_COLOR_TEXT_3, 0);
    lv_obj_set_style_pad_top(hint, TH_GAP, 0);
}

void scr_tasks_refresh(void)
{
    static task_t fresh[STORE_MAX_TASKS];
    int count = task_store_get_pending(fresh, STORE_MAX_TASKS);
    if (count == s_count && memcmp(fresh, s_tasks, count * sizeof(task_t)) == 0) return;

    int32_t scroll = lv_obj_get_scroll_y(s_content);
    memcpy(s_tasks, fresh, count * sizeof(task_t));
    s_count = count;
    rebuild();
    lv_obj_update_layout(s_content);
    lv_obj_scroll_to_y(s_content, scroll, LV_ANIM_OFF);   // no saltar arriba al completar
}

void scr_tasks_open(void)
{
    s_count = -1;                 // fuerza reconstruir (el día pudo cambiar)
    scr_tasks_refresh();
    lv_obj_scroll_to_y(s_content, 0, LV_ANIM_OFF);
    nav_push(s_scr);
}

static void back_cb(lv_event_t *e)
{
    nav_back();
}

lv_obj_t *scr_tasks_create(void)
{
    s_scr = lv_obj_create(NULL);
    lv_obj_remove_style_all(s_scr);
    lv_obj_add_style(s_scr, &th_style_screen, 0);
    lv_obj_remove_flag(s_scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(s_scr, LV_FLEX_FLOW_COLUMN);
    nav_register(s_scr);

    ui_nav_header_create(s_scr, "Hoy", "Tareas", back_cb);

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
    return s_scr;
}
