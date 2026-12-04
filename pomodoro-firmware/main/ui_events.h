#pragma once
/* Mensajes hacia la tarea de LVGL. Ninguna otra tarea toca objetos LVGL:
 * publican aquí y lvgl_task los aplica. */
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "Pomodoro/pomotask.h"

typedef enum {
    UI_EVENT_INTERVAL_END,      // pomodoro: terminó un intervalo (data.pomo_state = siguiente estado)
    UI_EVENT_WIFI,              // data.value = gui_wifi_t
    UI_EVENT_TASKS_UPDATED,     // cambió el store de tareas (data.value = task_source_t)
    UI_EVENT_NET_ERROR,         // error de red (mensaje guardado en main.c)
    UI_EVENT_WEATHER,           // nueva temperatura (leer con weather_get)
} ui_event_type_t;

typedef struct {
    pomodoro_state_t pomo_state;
    int value;
} ui_event_data_t;

typedef struct {
    ui_event_type_t type;
    ui_event_data_t data;
} ui_message_t;

extern QueueHandle_t ui_event_queue;
