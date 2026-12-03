#pragma once
/*
 * Store de tareas (fase 3): el modelo de datos del dispositivo, independiente de LVGL.
 *
 *  - La red escribe con task_store_set_from_json() (desde su propia tarea).
 *  - El store avisa con el callback de task_store_init(); main.c lo convierte en un
 *    UI_EVENT_TASKS_UPDATED y lvgl_task vuelve a leer con task_store_get_pending().
 *  - Todas las funciones son seguras entre tareas (mutex interno) y copian los datos:
 *    nadie guarda punteros al interior del store.
 *  - La última lista recibida se guarda en NVS y se carga al arrancar, para tener tareas
 *    aunque no haya red.
 *  - Cambios hechos en el dispositivo (completar, sumar pomodoros, posponer el aviso) se
 *    aplican al momento y quedan en una cola de pendientes (outbox, también en NVS) que se
 *    vuelve a aplicar sobre cada lista del servidor. Se envía por WebSocket
 *    (task_store_outbox_next) y cada entrada sale de la cola cuando el servidor confirma esa
 *    revisión (task_store_outbox_ack).
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#define STORE_MAX_TASKS   20     // tareas pendientes que guarda el dispositivo
#define TASK_ID_LEN       37     // UUID de Notion + '\0'
#define TASK_TITLE_LEN    64     // bytes UTF-8 + '\0' (se recorta sin partir caracteres)

/* Mismos valores que StatusNum / PriorityNum del backend (server-api/app/tools/tools.py) */
typedef enum {
    TASK_STATUS_NONE = 0,
    TASK_STATUS_PENDING = 1,
    TASK_STATUS_IN_PROGRESS = 2,
    TASK_STATUS_TODO = 3,
    TASK_STATUS_PAUSED = 4,
    TASK_STATUS_DONE = 5,
} task_status_t;

typedef enum {
    TASK_PRIORITY_NONE = 0,
    TASK_PRIORITY_HIGH = 1,
    TASK_PRIORITY_MEDIUM = 2,
    TASK_PRIORITY_LOW = 3,
} task_priority_t;

typedef struct {
    char id[TASK_ID_LEN];
    char title[TASK_TITLE_LEN];
    uint8_t status;            // task_status_t
    uint8_t priority;          // task_priority_t
    uint8_t category;          // CategoryNum del backend (ver theme_category())
    uint8_t pomodoros_est;
    uint8_t pomodoros_done;
    uint8_t uses_pomodoro;     // "Usa Pomodoro" en Notion
    int16_t due_minutes;       // hora local de la fecha límite en minutos desde 00:00; -1 = sin hora
    uint32_t due_date;         // fecha límite local AAAAMMDD; 0 = sin fecha
    uint32_t remind_at;        // "Recordatorio" (epoch); 0 = sin recordatorio
} task_t;

typedef enum {
    TASK_SOURCE_NONE,          // aún no hay datos
    TASK_SOURCE_CACHE,         // última lista guardada en NVS (sin confirmar con el servidor)
    TASK_SOURCE_SERVER,        // recibida del servidor en esta sesión
} task_source_t;

typedef void (*task_store_cb_t)(task_source_t source);

/* Requiere nvs_flash_init() hecho. Carga la caché y, si había, llama a on_change. */
void task_store_init(task_store_cb_t on_change);

/* Reemplaza la lista con la respuesta del backend (array JSON de /ws o /tasks).
 * Descarta las completadas, ordena por urgencia y se queda con STORE_MAX_TASKS.
 * Llama a on_change solo si cambió algo (contenido u origen). */
esp_err_t task_store_set_from_json(const char *json, size_t len);

/* Copia las tareas pendientes ordenadas por urgencia: atrasadas → con hora hoy → prioridad.
 * Devuelve cuántas copió. */
int task_store_get_pending(task_t *out, int max);

bool task_store_find(const char *id, task_t *out);
task_source_t task_store_source(void);

/* ---- Cambios desde el dispositivo (llamar desde cualquier tarea) ---- */

/* Marca la tarea como hecha: desaparece de las pendientes y queda en la cola. */
esp_err_t task_store_complete(const char *id);

/* Suma un pomodoro completado a la tarea (y a la cola). */
esp_err_t task_store_add_pomodoro(const char *id);

/* Fija (o borra, con 0) el recordatorio de la tarea (y lo pone en la cola). */
esp_err_t task_store_set_reminder(const char *id, uint32_t remind_at);

/* Cambios aún no enviados al servidor (para mostrarlo en la UI o depurar). */
int task_store_outbox_count(void);

/* ---- Sincronización (tarea de red) ---- */

/* Mensaje WebSocket con el primer cambio pendiente:
 *   {"t":"upd","id":"…","rev":N,"done":true,"cmp":3,"rem":"2026-12-03T20:40:00Z"|null}
 * Copia id y rev para casar la respuesta. false si la cola está vacía. */
bool task_store_outbox_next(char *buf, size_t size, char *id, uint32_t *rev);

/* El servidor respondió a (id, rev): si remove, la entrada sale de la cola (aplicada o
 * rechazada para siempre), salvo que haya cambiado después de enviarla (otra revisión). */
void task_store_outbox_ack(const char *id, uint32_t rev, bool remove);

/* ---- Fechas (sin estado) ---- */

typedef enum {
    TASK_DUE_NONE,             // sin fecha, o aún no hay hora real (SNTP)
    TASK_DUE_OVERDUE,          // fecha pasada, o hoy con hora ya pasada
    TASK_DUE_TODAY,
    TASK_DUE_TOMORROW,
    TASK_DUE_LATER,
} task_due_t;

/* Fecha local de hoy (AAAAMMDD) y minutos desde 00:00; 0 si aún no hay hora real. */
uint32_t task_today(int *now_minutes);
task_due_t task_due_state(const task_t *t, uint32_t today, int now_minutes);
