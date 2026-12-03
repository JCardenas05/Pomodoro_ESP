#include "screens/screens.h"
#include "power.h"
#include <stdio.h>
#include <string.h>
#include "theme.h"
#include "components/components.h"
#include "esp_log.h"

/*
 * Une el motor de recordatorios (store/reminders.c) con la UI: cada pocos segundos le pregunta
 * si toca un aviso y lo muestra como banner con Hecha / Posponer. Solo un banner a la vez:
 * mientras hay uno visible (o la hoja de posponer abierta) no se consulta al motor.
 */

static const char *TAG = "REMIND_UI";

#define POLL_EVERY_S   5

static char s_notify_id[TASK_ID_LEN];     // tarea del banner visible
static char s_snooze_id[TASK_ID_LEN];     // tarea de la hoja "Posponer"
static int s_poll_div;

/* ------------------------------------------------------------------ */
/* Posponer                                                            */
/* ------------------------------------------------------------------ */

static void snooze_chosen_cb(int index, void *user_data)
{
    if (index < 0) return;                     // cancelado: el aviso sigue pendiente
    task_t t;
    if (!task_store_find(s_snooze_id, &t)) return;

    time_t now = time(NULL);
    time_t until = index == 0 ? now + 10 * 60 : index == 1 ? now + 60 * 60 : reminders_tomorrow(&t);
    reminders_snooze(s_snooze_id, until);

    char when[40], msg[56];
    fmt_when(until, true, when, sizeof(when));
    snprintf(msg, sizeof(msg), "Te aviso %s", when);
    ui_toast_show(TH_ICON_SNOOZE, TH_COLOR_ORANGE, msg);
    scr_detail_refresh();                      // la fila "Aviso" del detalle
}

void reminder_ui_snooze(const char *task_id)
{
    static const char *const options[] = { "10 min", "1 hora", "Mañana" };
    if (task_today(NULL) == 0) {
        ui_toast_show(TH_ICON_ALERT, TH_COLOR_ORANGE, "Aún no hay hora de internet");
        return;
    }
    strlcpy(s_snooze_id, task_id, sizeof(s_snooze_id));
    ui_sheet_show("Avisarme de nuevo en", options, 3, snooze_chosen_cb, NULL);
}

/* ------------------------------------------------------------------ */
/* Banner                                                              */
/* ------------------------------------------------------------------ */

static void notify_cb(ui_notify_action_t action, void *user_data)
{
    char id[TASK_ID_LEN];
    strlcpy(id, s_notify_id, sizeof(id));
    s_notify_id[0] = '\0';
    s_poll_div = 0;                            // el siguiente aviso, unos segundos después

    switch (action) {
    case UI_NOTIFY_DONE: {
        reminders_attended(id);
        const char *focus_id = scr_focus_task_id();
        if (focus_id && strcmp(focus_id, id) == 0) pomodoro_reset();
        if (task_store_complete(id) == ESP_OK) {
            ui_toast_show(TH_ICON_CHECK_CIRCLE, TH_COLOR_GREEN, "Tarea completada");
        }
        break;
    }
    case UI_NOTIFY_SNOOZE:
        reminder_ui_snooze(id);
        break;
    case UI_NOTIFY_OPEN:
        reminders_attended(id);
        scr_detail_open(id);
        break;
    case UI_NOTIFY_DISMISSED:
        ESP_LOGI(TAG, "Aviso descartado; se repetirá");
        break;
    }
}

static void show(const task_t *t)
{
    reminder_info_t info = { 0 };
    reminders_get(t->id, &info);

    char sub[64];
    const char *cat = theme_category(t->category)->name;
    if (info.snoozed) {
        snprintf(sub, sizeof(sub), "Pospuesta · %s", cat);
    } else if (t->due_minutes >= 0) {
        snprintf(sub, sizeof(sub), "A las %d:%02d · %s", t->due_minutes / 60, t->due_minutes % 60, cat);
    } else {
        snprintf(sub, sizeof(sub), "%s", cat);
    }
    lv_color_t color = t->priority == TASK_PRIORITY_HIGH ? TH_COLOR_RED : TH_COLOR_ORANGE;

    strlcpy(s_notify_id, t->id, sizeof(s_notify_id));
    power_wake();
    ui_notify_show(TH_ICON_ALARM, color, t->title, sub, notify_cb, NULL);
}

void reminder_ui_show_pending(void)
{
    if (ui_notify_is_visible() || ui_sheet_is_visible()) return;
    task_t t;
    if (reminders_latest_pending(&t)) show(&t);
}

void reminder_ui_tick(void)
{
    if (++s_poll_div < POLL_EVERY_S) return;
    s_poll_div = 0;
    if (ui_notify_is_visible() || ui_sheet_is_visible()) return;

    task_t t;
    if (reminders_poll(scr_focus_is_running(), &t)) show(&t);
}
