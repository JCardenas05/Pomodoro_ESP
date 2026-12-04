#include "gui.h"
#include "theme.h"
#include "nav.h"
#include "components/components.h"
#include "screens/screens.h"
#include "power.h"
#include <stdio.h>
#include "esp_log.h"




static const char *TAG = "GUI";

static bool s_server_synced;   // ya llegaron datos del servidor en esta sesión

void gui_set_wifi(gui_wifi_t state)
{
    switch (state) {
    case GUI_WIFI_CONNECTING:   scr_today_set_wifi_icon(TH_ICON_WIFI, TH_COLOR_TEXT_2, true);      break;
    case GUI_WIFI_CONNECTED:    scr_today_set_wifi_icon(TH_ICON_WIFI, TH_COLOR_TEXT, false);       break;
    case GUI_WIFI_DISCONNECTED: scr_today_set_wifi_icon(TH_ICON_WIFI_OFF, TH_COLOR_RED, false);    break;
    }
}

void gui_tasks_changed(task_source_t source)
{
    scr_today_refresh(true);
    scr_tasks_refresh();
    scr_detail_refresh();
    scr_focus_refresh();

    static task_t tmp[STORE_MAX_TASKS];
    int count = task_store_get_pending(tmp, STORE_MAX_TASKS);
    ESP_LOGI(TAG, "%d tareas pendientes (%s)", count,
             source == TASK_SOURCE_CACHE ? "caché" : "servidor");

    if (source == TASK_SOURCE_SERVER && !s_server_synced) {
        s_server_synced = true;
        char msg[40];
        snprintf(msg, sizeof(msg), count == 1 ? "1 tarea sincronizada" : "%d tareas sincronizadas", count);
        gui_show_banner(TH_ICON_REFRESH, TH_COLOR_BLUE, msg);
    }
}

void gui_pomodoro_interval_end(pomodoro_state_t next)
{
    power_wake();
    scr_focus_interval_end(next);
}

void gui_show_banner(const char *icon, lv_color_t color, const char *text)
{
    if (scr_focus_is_running()) {
        ESP_LOGI(TAG, "Aviso omitido durante el enfoque: %s", text);
        return;
    }
    ui_toast_show(icon, color, text);
}

static void tick_cb(lv_timer_t *t)
{
    scr_focus_tick();
    reminder_ui_tick();
    scr_today_tick();
}

void gui_init(lv_display_t *disp)
{
    theme_init(disp);
    ui_banner_init();
    reminders_init();

    lv_obj_t *today = scr_today_create();
    scr_tasks_create();
    scr_detail_create();
    scr_focus_create();
    scr_settings_create();
    nav_init(today);

    lv_timer_create(tick_cb, 1000, NULL);
}

void gui_start(void)
{
    power_init();
}

void gui_weather_changed(void)
{
    scr_today_update_weather();
}
