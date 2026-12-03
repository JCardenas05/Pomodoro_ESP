#pragma once
/*
 * Interfaz de Focus_ESP: punto de entrada de main.c hacia la UI. Todas las funciones deben
 * llamarse desde lvgl_task. Las pantallas están en gui/screens/ (Hoy, Tareas, Detalle,
 * Enfoque) y se navega entre ellas con gui/nav.h.
 */
#include <stdbool.h>
#include "lvgl.h"
#include "task_store.h"
#include "Pomodoro/pomotask.h"

typedef enum {
    GUI_WIFI_CONNECTING,
    GUI_WIFI_CONNECTED,
    GUI_WIFI_DISCONNECTED,
} gui_wifi_t;

void gui_init(lv_display_t *disp);
void gui_start(void);       // tras el primer frame: enciende la luz y arranca la gestión de energía
void gui_set_wifi(gui_wifi_t state);
void gui_weather_changed(void);     // nueva temperatura (system/weather.h)

/* El store de tareas cambió: las pantallas vuelven a leerlo. */
void gui_tasks_changed(task_source_t source);

/* Terminó un intervalo del pomodoro; next = estado que empieza. */
void gui_pomodoro_interval_end(pomodoro_state_t next);

/* Aviso breve de red/sistema (se omite durante un enfoque: modo concentración). icon: TH_ICON_* */
void gui_show_banner(const char *icon, lv_color_t color, const char *text);
