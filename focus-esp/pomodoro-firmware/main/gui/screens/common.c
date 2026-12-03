#include "screens.h"
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "theme.h"
#include "components/components.h"
#include "esp_log.h"

static const char *TAG = "SCREENS";

const char *const g_months[12] = {
    "enero", "febrero", "marzo", "abril", "mayo", "junio",
    "julio", "agosto", "septiembre", "octubre", "noviembre", "diciembre",
};
const char *const g_months_short[12] = {
    "ene", "feb", "mar", "abr", "may", "jun", "jul", "ago", "sep", "oct", "nov", "dic",
};
static const char *const k_weekdays[7] = {
    "domingo", "lunes", "martes", "miércoles", "jueves", "viernes", "sábado",
};

#define DATE_DAY(d)    ((int)((d) % 100))
#define DATE_MONTH(d)  ((int)((d) / 100 % 100))
#define DATE_YEAR(d)   ((int)((d) / 10000))

const char *fmt_due_short(const task_t *t, uint32_t today, int now_min,
                          char *buf, size_t size, lv_color_t *color)
{
    switch (task_due_state(t, today, now_min)) {
    case TASK_DUE_OVERDUE:
        *color = TH_COLOR_RED;
        return "Atrasada";
    case TASK_DUE_TODAY:
        *color = TH_COLOR_ORANGE;
        if (t->due_minutes < 0) return "Hoy";
        snprintf(buf, size, "%d:%02d", t->due_minutes / 60, t->due_minutes % 60);
        return buf;
    case TASK_DUE_TOMORROW:
        *color = TH_COLOR_TEXT_2;
        return "Mañana";
    default:
        break;
    }
    if (t->priority == TASK_PRIORITY_HIGH) {
        *color = TH_COLOR_RED;
        return "Alta";
    }
    if (t->due_date != 0) {
        *color = TH_COLOR_TEXT_2;
        snprintf(buf, size, "%d %s", DATE_DAY(t->due_date), g_months_short[DATE_MONTH(t->due_date) - 1]);
        return buf;
    }
    return NULL;
}

void fmt_due_long(const task_t *t, uint32_t today, int now_min, char *buf, size_t size)
{
    if (t->due_date == 0) {
        snprintf(buf, size, "Sin fecha");
        return;
    }
    char time_part[12] = "";
    if (t->due_minutes >= 0) {
        snprintf(time_part, sizeof(time_part), ", %d:%02d", t->due_minutes / 60, t->due_minutes % 60);
    }
    task_due_t due = task_due_state(t, today, now_min);
    if (due == TASK_DUE_TODAY || (due == TASK_DUE_OVERDUE && t->due_date == today)) {
        snprintf(buf, size, "Hoy%s", time_part);
        return;
    }
    if (due == TASK_DUE_TOMORROW) {
        snprintf(buf, size, "Mañana%s", time_part);
        return;
    }
    struct tm tm = {
        .tm_year = DATE_YEAR(t->due_date) - 1900,
        .tm_mon = DATE_MONTH(t->due_date) - 1,
        .tm_mday = DATE_DAY(t->due_date),
        .tm_hour = 12,
    };
    mktime(&tm);                                  // calcula el día de la semana
    snprintf(buf, size, "%s %d de %s%s", k_weekdays[tm.tm_wday], tm.tm_mday,
             g_months[tm.tm_mon], time_part);
}

void fmt_when(time_t at, bool sentence, char *buf, size_t size)
{
    time_t now = time(NULL);
    struct tm tm_at, tm_now;
    localtime_r(&at, &tm_at);
    localtime_r(&now, &tm_now);
    tm_now.tm_mday += 1;                          // mañana, normalizado
    tm_now.tm_hour = 12;
    time_t tomorrow_noon = mktime(&tm_now);
    struct tm tm_tom;
    localtime_r(&tomorrow_noon, &tm_tom);
    localtime_r(&now, &tm_now);

    bool today = tm_at.tm_year == tm_now.tm_year && tm_at.tm_yday == tm_now.tm_yday;
    bool tomorrow = tm_at.tm_year == tm_tom.tm_year && tm_at.tm_yday == tm_tom.tm_yday;
    int h = tm_at.tm_hour, m = tm_at.tm_min;
    const char *mon = g_months_short[tm_at.tm_mon];
    if (sentence) {
        if (today) snprintf(buf, size, "a las %d:%02d", h, m);
        else if (tomorrow) snprintf(buf, size, "mañana a las %d:%02d", h, m);
        else snprintf(buf, size, "el %d %s a las %d:%02d", tm_at.tm_mday, mon, h, m);
    } else {
        if (today) snprintf(buf, size, "%d:%02d", h, m);
        else if (tomorrow) snprintf(buf, size, "Mañana, %d:%02d", h, m);
        else snprintf(buf, size, "%d %s, %d:%02d", tm_at.tm_mday, mon, h, m);
    }
}

/* ------------------------------------------------------------------ */
/* Completar con check animado                                         */
/* ------------------------------------------------------------------ */

#define COMPLETE_CHECK_SIZE  72
#define COMPLETE_HOLD_MS     650

typedef struct {
    char id[TASK_ID_LEN];
    void (*on_done)(void);
    lv_obj_t *overlay;
} complete_ctx_t;

static void complete_finish_cb(lv_timer_t *t)
{
    complete_ctx_t *ctx = lv_timer_get_user_data(t);
    lv_obj_delete(ctx->overlay);

    if (scr_focus_task_id() && strcmp(scr_focus_task_id(), ctx->id) == 0) {
        pomodoro_reset();                        // la sesión de enfoque era de esta tarea
    }
    esp_err_t err = task_store_complete(ctx->id);
    if (err == ESP_OK) ui_toast_show(TH_ICON_CHECK_CIRCLE, TH_COLOR_GREEN, "Tarea completada");
    else ESP_LOGW(TAG, "No se pudo completar %s: %s", ctx->id, esp_err_to_name(err));

    if (ctx->on_done) ctx->on_done();
    lv_free(ctx);
}

void screens_complete_task(const char *task_id, void (*on_done)(void))
{
    complete_ctx_t *ctx = lv_malloc_zeroed(sizeof(*ctx));
    LV_ASSERT_MALLOC(ctx);
    strlcpy(ctx->id, task_id, sizeof(ctx->id));
    ctx->on_done = on_done;

    // Capa que oscurece la pantalla y bloquea toques mientras se ve el check
    ctx->overlay = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(ctx->overlay);
    lv_obj_set_size(ctx->overlay, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(ctx->overlay, TH_COLOR_BG, 0);
    lv_obj_set_style_bg_opa(ctx->overlay, LV_OPA_50, 0);
    lv_obj_add_flag(ctx->overlay, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(ctx->overlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_move_background(ctx->overlay);         // debajo de los banners

    lv_obj_t *check = ui_check_create(ctx->overlay, COMPLETE_CHECK_SIZE);
    lv_obj_center(check);
    ui_check_set_checked(check, true, true);

    lv_timer_t *timer = lv_timer_create(complete_finish_cb, COMPLETE_HOLD_MS, ctx);
    lv_timer_set_repeat_count(timer, 1);
}
