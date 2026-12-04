#pragma once
/*
 * Motor de recordatorios (fase 5). Lógica pura, sin LVGL: decide qué aviso toca mostrar.
 *
 *  - Cada tarea pendiente avisa a la hora de su "Recordatorio" de Notion (remind_at) o, si no
 *    tiene, a la hora de su fecha límite (si la fecha tiene hora).
 *  - Un aviso no atendido se repite cada REMIND_REPEAT_MIN, hasta REMIND_MAX_SHOWS veces, y
 *    sigue contando como pendiente (campana de "Hoy") hasta que se atiende.
 *  - Atender = abrir la tarea desde el aviso, marcarla hecha o posponerla.
 *  - Posponer fija el "Recordatorio" de la tarea (en el store y, por la cola, en Notion), no la
 *    fecha límite. Vale para cualquier tarea. Si la fecha o el recordatorio cambian en Notion,
 *    el aviso se recalcula.
 *  - El estado se guarda en NVS: tras reiniciar no se repiten avisos ya atendidos.
 *
 * No es seguro entre tareas: llamar solo desde lvgl_task (lo usa la UI en su tick).
 */
#include <stdbool.h>
#include <time.h>
#include "task_store.h"

#define REMIND_REPEAT_MIN     10      // repetir un aviso no atendido cada 10 min
#define REMIND_MAX_SHOWS      3       // veces que baja el banner como máximo
#define REMIND_GRACE_MIN      30      // al ver por primera vez una tarea ya pasada: avisar si
                                      // pasó hace menos de esto; si no, solo sale "Atrasada"
#define REMIND_MORNING_MIN    (9 * 60)   // "Mañana" sin hora = mañana a las 9:00

void reminders_init(void);

/* Revisa las tareas pendientes. Si toca mostrar un aviso, lo marca como mostrado, copia la
 * tarea en *out y devuelve true. focus_running: hay un pomodoro de enfoque en marcha (solo
 * avisan las tareas de prioridad alta; el resto espera al descanso). */
bool reminders_poll(bool focus_running, task_t *out);

/* Se atendió el aviso (se abrió la tarea o se marcó hecha): no vuelve a sonar. */
void reminders_attended(const char *id);

/* Pospone el aviso de la tarea hasta `until` (redondeado al minuto). */
void reminders_snooze(const char *id, time_t until);

/* Hora de "Mañana" para posponer: mañana a la hora de la tarea, o a REMIND_MORNING_MIN. */
time_t reminders_tomorrow(const task_t *t);

/* Avisos que ya sonaron y no se atendieron. */
int reminders_pending_count(void);

/* El aviso pendiente más reciente (para volver a mostrarlo); false si no hay. */
bool reminders_latest_pending(task_t *out);

typedef struct {
    time_t at;          // próximo aviso (o el último, si ya sonó)
    bool snoozed;       // lo pospuso el usuario
    bool ringing;       // sonó y no se atendió
} reminder_info_t;

/* Aviso programado o pendiente de una tarea; false si no tiene (sin hora, o ya atendido). */
bool reminders_get(const char *id, reminder_info_t *out);
