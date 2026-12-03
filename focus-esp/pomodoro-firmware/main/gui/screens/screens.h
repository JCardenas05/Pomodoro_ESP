#pragma once
/*
 * Pantallas de Focus_ESP (fase 4). Todas se crean una vez en gui_init y se navega entre ellas
 * con nav.h. Funciones solo para lvgl_task.
 *
 *   Hoy ──(swipe izq. / "Todas las tareas")──> Tareas
 *    │ toque en fila o en "Ahora"                │ toque en fila
 *    └────────────> Detalle <───────────────────┘
 *                      │ "Empezar enfoque"
 *                      └──> Enfoque
 */
#include <stdbool.h>
#include <stddef.h>
#include <time.h>
#include "lvgl.h"
#include "task_store.h"
#include "Pomodoro/pomotask.h"
#include "reminders.h"

/* ---- Hoy (raíz) ---- */
lv_obj_t *scr_today_create(void);
void scr_today_refresh(bool animate);       // vuelve a leer el store
void scr_today_tick(void);                  // cada segundo: reloj, día y enfoque en curso
void scr_today_set_wifi_icon(const char *icon, lv_color_t color, bool pulse);
void scr_today_set_battery(int mv, int percent);
void scr_today_update_weather(void);                // relee system/weather.h    // mv = 0: sin batería (se oculta)

/* ---- Ajustes ---- */
lv_obj_t *scr_settings_create(void);
void scr_settings_open(void);

/* ---- Tareas (todas, agrupadas) ---- */
lv_obj_t *scr_tasks_create(void);
void scr_tasks_refresh(void);
void scr_tasks_open(void);

/* ---- Detalle ---- */
lv_obj_t *scr_detail_create(void);
void scr_detail_open(const char *task_id);
void scr_detail_refresh(void);              // si la tarea ya no está pendiente, vuelve atrás

/* ---- Enfoque (pomodoro) ---- */
lv_obj_t *scr_focus_create(void);
void scr_focus_start(const char *task_id);  // inicia un pomodoro para la tarea y abre la pantalla
void scr_focus_open(void);                  // abre la pantalla de la sesión en curso
void scr_focus_tick(void);
void scr_focus_interval_end(pomodoro_state_t next);
void scr_focus_refresh(void);               // la tarea pudo cambiar o completarse
const char *scr_focus_task_id(void);        // tarea en enfoque, o NULL si no hay sesión
bool scr_focus_is_running(void);            // enfoque corriendo (no pausado ni en descanso)

/* ---- Recordatorios (reminder_ui.c): banners y "Posponer" sobre store/reminders.h ---- */
void reminder_ui_tick(void);                     // cada segundo, desde gui.c
void reminder_ui_snooze(const char *task_id);    // hoja "Posponer" (10 min / 1 hora / Mañana)
void reminder_ui_show_pending(void);             // vuelve a mostrar el último aviso sin atender

/* ---- Formato compartido ---- */
extern const char *const g_months[12];
extern const char *const g_months_short[12];

/* Texto corto del vencimiento para filas ("Atrasada", "15:00", "Hoy", "Mañana", "Alta",
 * "15 dic") con su color; NULL si no hay nada que mostrar. */
const char *fmt_due_short(const task_t *t, uint32_t today, int now_min,
                          char *buf, size_t size, lv_color_t *color);

/* Texto largo para el detalle ("Hoy, 15:00", "Mañana", "lunes 7 de diciembre", "Sin fecha"). */
void fmt_due_long(const task_t *t, uint32_t today, int now_min, char *buf, size_t size);

/* Hora de un aviso. sentence = true: "a las 15:40", "mañana a las 9:00", "el 7 dic a las 9:00"
 * (para "Te aviso …"); false: "15:40", "Mañana, 9:00", "7 dic, 9:00". */
void fmt_when(time_t at, bool sentence, char *buf, size_t size);

/* Completar una tarea con el check animado; on_done se llama al terminar (o NULL). */
void screens_complete_task(const char *task_id, void (*on_done)(void));
