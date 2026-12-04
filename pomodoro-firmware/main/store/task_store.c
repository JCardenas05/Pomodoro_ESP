#include "task_store.h"
#include "task_json.h"
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "nvs.h"

static const char *TAG = "STORE";

#define PARSE_MAX         50          // el backend manda hasta 50 (page_size de Notion)

#define NVS_NAMESPACE     "focus"
#define NVS_KEY_TASKS     "tasks"
#define NVS_KEY_OUTBOX    "outbox"
#define CACHE_MAGIC       0x464F4353  // "FOCS"
#define CACHE_VERSION     2           // subir al cambiar task_t
#define OUTBOX_VERSION    2           // subir al cambiar outbox_entry_t
#define OUTBOX_MAX        32

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t task_size;
    uint32_t count;
} cache_header_t;

static SemaphoreHandle_t s_mutex;
static task_t s_tasks[STORE_MAX_TASKS];
static int s_count;
static task_source_t s_source = TASK_SOURCE_NONE;
static task_store_cb_t s_on_change;

/* Cambios hechos en el dispositivo y aún no confirmados por el servidor. Los valores son
 * absolutos (no incrementos): reenviar una entrada no cuenta un cambio dos veces. */
typedef struct {
    char id[TASK_ID_LEN];
    uint8_t done;              // 1 = completada en el dispositivo
    uint8_t cmp_set;           // 1 = fijar pomodoros completados a cmp
    uint8_t cmp;
    uint8_t rem_set;           // 1 = fijar el recordatorio a rem (0 = borrarlo)
    uint32_t rem;
    uint32_t rev;              // sube con cada cambio; el ack solo borra la revisión enviada
} outbox_entry_t;

static uint32_t s_next_rev = 1;

static outbox_entry_t s_outbox[OUTBOX_MAX];
static int s_outbox_count;

/* ------------------------------------------------------------------ */
/* Fechas                                                              */
/* ------------------------------------------------------------------ */

static uint32_t tm_to_date(const struct tm *tm)
{
    return (uint32_t)((tm->tm_year + 1900) * 10000 + (tm->tm_mon + 1) * 100 + tm->tm_mday);
}

uint32_t task_today(int *now_minutes)
{
    time_t now = time(NULL);
    struct tm tm_now;
    localtime_r(&now, &tm_now);
    if (tm_now.tm_year + 1900 < 2024) {          // aún sin hora de internet
        if (now_minutes) *now_minutes = 0;
        return 0;
    }
    if (now_minutes) *now_minutes = tm_now.tm_hour * 60 + tm_now.tm_min;
    return tm_to_date(&tm_now);
}

static uint32_t next_day(uint32_t date)
{
    struct tm tm = {
        .tm_year = (int)(date / 10000) - 1900,
        .tm_mon = (int)(date / 100 % 100) - 1,
        .tm_mday = (int)(date % 100) + 1,
        .tm_hour = 12,                            // lejos de cambios de horario
    };
    mktime(&tm);                                  // normaliza fin de mes/año
    return tm_to_date(&tm);
}

task_due_t task_due_state(const task_t *t, uint32_t today, int now_minutes)
{
    if (t->due_date == 0 || today == 0) return TASK_DUE_NONE;
    if (t->due_date < today) return TASK_DUE_OVERDUE;
    if (t->due_date == today) {
        return (t->due_minutes >= 0 && t->due_minutes < now_minutes) ? TASK_DUE_OVERDUE : TASK_DUE_TODAY;
    }
    return t->due_date == next_day(today) ? TASK_DUE_TOMORROW : TASK_DUE_LATER;
}

/* ------------------------------------------------------------------ */
/* Orden por urgencia                                                  */
/* ------------------------------------------------------------------ */

static uint32_t s_sort_today;
static int s_sort_now;

static int priority_rank(uint8_t p)
{
    return (p >= TASK_PRIORITY_HIGH && p <= TASK_PRIORITY_LOW) ? p : 4;   // sin prioridad al final
}

/* atrasadas (la más antigua primero) → hoy (con hora, por hora; luego sin hora) → resto;
 * dentro de cada grupo: prioridad, luego fecha (sin fecha al final) */
static int compare_urgency(const void *pa, const void *pb)
{
    const task_t *a = pa, *b = pb;
    task_due_t da = task_due_state(a, s_sort_today, s_sort_now);
    task_due_t db = task_due_state(b, s_sort_today, s_sort_now);
    int ga = da == TASK_DUE_OVERDUE ? 0 : da == TASK_DUE_TODAY ? 1 : 2;
    int gb = db == TASK_DUE_OVERDUE ? 0 : db == TASK_DUE_TODAY ? 1 : 2;
    if (ga != gb) return ga - gb;

    if (ga == 0 && a->due_date != b->due_date) return a->due_date < b->due_date ? -1 : 1;
    if (ga == 1) {
        int ma = a->due_minutes < 0 ? 24 * 60 : a->due_minutes;
        int mb = b->due_minutes < 0 ? 24 * 60 : b->due_minutes;
        if (ma != mb) return ma - mb;
    }
    int pa_rank = priority_rank(a->priority), pb_rank = priority_rank(b->priority);
    if (pa_rank != pb_rank) return pa_rank - pb_rank;

    uint32_t fa = a->due_date ? a->due_date : UINT32_MAX;
    uint32_t fb = b->due_date ? b->due_date : UINT32_MAX;
    if (fa != fb) return fa < fb ? -1 : 1;
    return strcmp(a->title, b->title);
}

static void sort_by_urgency(task_t *tasks, int count)
{
    // qsort no admite contexto: la fecha de referencia va en estáticos, protegidos porque
    // esta función solo se llama con s_mutex tomado.
    s_sort_today = task_today(&s_sort_now);
    qsort(tasks, count, sizeof(task_t), compare_urgency);
}

/* ------------------------------------------------------------------ */
/* Caché en NVS                                                        */
/* ------------------------------------------------------------------ */

/* Blob = cabecera + `count` elementos de `item_size` bytes */
static void blob_save(const char *key, uint16_t version, const void *items, size_t item_size, int count)
{
    size_t size = sizeof(cache_header_t) + count * item_size;
    uint8_t *blob = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!blob) return;
    cache_header_t hdr = { CACHE_MAGIC, version, (uint16_t)item_size, (uint32_t)count };
    memcpy(blob, &hdr, sizeof(hdr));
    memcpy(blob + sizeof(hdr), items, count * item_size);

    nvs_handle_t nvs;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &nvs);
    if (err == ESP_OK) {
        err = nvs_set_blob(nvs, key, blob, size);
        if (err == ESP_OK) err = nvs_commit(nvs);
        nvs_close(nvs);
    }
    free(blob);
    if (err == ESP_OK) ESP_LOGI(TAG, "NVS \"%s\" guardado: %d elementos (%u B)", key, count, (unsigned)size);
    else ESP_LOGW(TAG, "No se pudo guardar \"%s\": %s", key, esp_err_to_name(err));
}

static int blob_load(const char *key, uint16_t version, void *out, size_t item_size, int max)
{
    nvs_handle_t nvs;
    if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &nvs) != ESP_OK) return 0;   // primera vez

    int count = 0;
    size_t size = 0;
    uint8_t *blob = NULL;
    if (nvs_get_blob(nvs, key, NULL, &size) == ESP_OK && size >= sizeof(cache_header_t)) {
        blob = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
    if (blob && nvs_get_blob(nvs, key, blob, &size) == ESP_OK) {
        cache_header_t hdr;
        memcpy(&hdr, blob, sizeof(hdr));
        if (hdr.magic == CACHE_MAGIC && hdr.version == version && hdr.task_size == item_size
            && hdr.count <= (uint32_t)max && size == sizeof(hdr) + hdr.count * item_size) {
            count = (int)hdr.count;
            memcpy(out, blob + sizeof(hdr), count * item_size);
        } else {
            ESP_LOGW(TAG, "NVS \"%s\" de otra versión: se ignora", key);
        }
    }
    free(blob);
    nvs_close(nvs);
    return count;
}

static void cache_save(const task_t *tasks, int count)
{
    blob_save(NVS_KEY_TASKS, CACHE_VERSION, tasks, sizeof(task_t), count);
}

/* Guarda una copia de la cola (llamar sin s_mutex: escribir en flash es lento) */
static void outbox_save(void)
{
    // Copia en memoria dinámica: pueden llamarla a la vez la tarea de red y la de UI
    outbox_entry_t *copy = heap_caps_malloc(sizeof(s_outbox), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!copy) return;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    int count = s_outbox_count;
    memcpy(copy, s_outbox, count * sizeof(outbox_entry_t));
    xSemaphoreGive(s_mutex);
    blob_save(NVS_KEY_OUTBOX, OUTBOX_VERSION, copy, sizeof(outbox_entry_t), count);
    free(copy);
}

/* ------------------------------------------------------------------ */
/* Cola de cambios (con s_mutex tomado)                                */
/* ------------------------------------------------------------------ */

static int find_task(const task_t *tasks, int count, const char *id)
{
    for (int i = 0; i < count; i++) {
        if (strcmp(tasks[i].id, id) == 0) return i;
    }
    return -1;
}

static outbox_entry_t *outbox_get(const char *id, bool create)
{
    for (int i = 0; i < s_outbox_count; i++) {
        if (strcmp(s_outbox[i].id, id) == 0) return &s_outbox[i];
    }
    if (!create || s_outbox_count >= OUTBOX_MAX) return NULL;
    outbox_entry_t *e = &s_outbox[s_outbox_count++];
    memset(e, 0, sizeof(*e));
    strlcpy(e->id, id, sizeof(e->id));
    return e;
}

static void outbox_touch(outbox_entry_t *e)
{
    e->rev = s_next_rev++;
}

/* Aplica la cola a una lista recién llegada del servidor. Las entradas cuya tarea ya no viene
 * en la lista (hecha o borrada en Notion) se descartan. Devuelve si la cola cambió. */
static bool outbox_apply(task_t *tasks, int *count)
{
    bool outbox_changed = false;
    for (int i = 0; i < s_outbox_count; ) {
        outbox_entry_t *e = &s_outbox[i];
        int idx = find_task(tasks, *count, e->id);
        if (idx < 0) {
            ESP_LOGI(TAG, "Cola: %s ya no está pendiente en el servidor, se descarta", e->id);
            memmove(&s_outbox[i], &s_outbox[i + 1], (s_outbox_count - i - 1) * sizeof(outbox_entry_t));
            s_outbox_count--;
            outbox_changed = true;
            continue;
        }
        if (e->done) {
            memmove(&tasks[idx], &tasks[idx + 1], (*count - idx - 1) * sizeof(task_t));
            (*count)--;
        } else {
            if (e->cmp_set) tasks[idx].pomodoros_done = e->cmp;
            if (e->rem_set) tasks[idx].remind_at = e->rem;
        }
        i++;
    }
    return outbox_changed;
}

/* ------------------------------------------------------------------ */
/* API                                                                 */
/* ------------------------------------------------------------------ */

void task_store_init(task_store_cb_t on_change)
{
    s_mutex = xSemaphoreCreateMutex();
    s_on_change = on_change;

    s_outbox_count = blob_load(NVS_KEY_OUTBOX, OUTBOX_VERSION, s_outbox, sizeof(outbox_entry_t), OUTBOX_MAX);
    for (int i = 0; i < s_outbox_count; i++) {
        if (s_outbox[i].rev >= s_next_rev) s_next_rev = s_outbox[i].rev + 1;
    }
    if (s_outbox_count) ESP_LOGI(TAG, "Cola de cambios pendientes: %d", s_outbox_count);

    int count = blob_load(NVS_KEY_TASKS, CACHE_VERSION, s_tasks, sizeof(task_t), STORE_MAX_TASKS);
    if (count > 0) {
        s_count = count;
        s_source = TASK_SOURCE_CACHE;
        ESP_LOGI(TAG, "Caché cargada: %d tareas", count);
        if (s_on_change) s_on_change(s_source);
    }
}

esp_err_t task_store_set_from_json(const char *json, size_t len)
{
    task_t *parsed = heap_caps_malloc(PARSE_MAX * sizeof(task_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!parsed) return ESP_ERR_NO_MEM;

    int count = task_json_parse(json, len, parsed, PARSE_MAX);
    if (count < 0) {
        free(parsed);
        return ESP_ERR_INVALID_RESPONSE;
    }

    // Solo pendientes (el webhook del backend también manda las completadas)
    int pending = 0;
    for (int i = 0; i < count; i++) {
        if (parsed[i].status != TASK_STATUS_DONE) parsed[pending++] = parsed[i];
    }
    // Ordenar antes de recortar: si sobran, se pierden las menos urgentes
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    bool outbox_changed = outbox_apply(parsed, &pending);
    sort_by_urgency(parsed, pending);
    if (pending > STORE_MAX_TASKS) {
        ESP_LOGW(TAG, "%d pendientes, se guardan las %d más urgentes", pending, STORE_MAX_TASKS);
        pending = STORE_MAX_TASKS;
    }
    bool changed = pending != s_count || memcmp(parsed, s_tasks, pending * sizeof(task_t)) != 0;
    bool source_changed = s_source != TASK_SOURCE_SERVER;
    if (changed) {
        memcpy(s_tasks, parsed, pending * sizeof(task_t));
        s_count = pending;
    }
    s_source = TASK_SOURCE_SERVER;
    xSemaphoreGive(s_mutex);

    ESP_LOGI(TAG, "%d tareas recibidas, %d pendientes%s", count, pending, changed ? "" : " (sin cambios)");
    if (changed) cache_save(parsed, pending);
    if (outbox_changed) outbox_save();
    free(parsed);

    if ((changed || source_changed) && s_on_change) s_on_change(TASK_SOURCE_SERVER);
    return ESP_OK;
}

/* Tras un cambio local: guarda caché y cola, y avisa */
static void commit_local_change(void)
{
    task_t *copy = heap_caps_malloc(sizeof(s_tasks), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!copy) return;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    int count = s_count;
    memcpy(copy, s_tasks, count * sizeof(task_t));
    task_source_t source = s_source;
    xSemaphoreGive(s_mutex);

    cache_save(copy, count);
    free(copy);
    outbox_save();
    if (s_on_change) s_on_change(source);
}

esp_err_t task_store_complete(const char *id)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    int idx = find_task(s_tasks, s_count, id);
    outbox_entry_t *e = idx >= 0 ? outbox_get(id, true) : NULL;
    if (e) {
        e->done = 1;
        outbox_touch(e);
        memmove(&s_tasks[idx], &s_tasks[idx + 1], (s_count - idx - 1) * sizeof(task_t));
        s_count--;
    }
    xSemaphoreGive(s_mutex);

    if (idx < 0) return ESP_ERR_NOT_FOUND;
    if (!e) {
        ESP_LOGE(TAG, "Cola de cambios llena (%d)", OUTBOX_MAX);
        return ESP_ERR_NO_MEM;
    }
    ESP_LOGI(TAG, "Tarea %s completada en el dispositivo", id);
    commit_local_change();
    return ESP_OK;
}

esp_err_t task_store_add_pomodoro(const char *id)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    int idx = find_task(s_tasks, s_count, id);
    outbox_entry_t *e = idx >= 0 ? outbox_get(id, true) : NULL;
    if (e) {
        if (s_tasks[idx].pomodoros_done < 255) s_tasks[idx].pomodoros_done++;
        e->cmp_set = 1;
        e->cmp = s_tasks[idx].pomodoros_done;
        outbox_touch(e);
    }
    xSemaphoreGive(s_mutex);

    if (idx < 0) return ESP_ERR_NOT_FOUND;
    if (!e) return ESP_ERR_NO_MEM;
    ESP_LOGI(TAG, "Pomodoro sumado a %s", id);
    commit_local_change();
    return ESP_OK;
}

esp_err_t task_store_set_reminder(const char *id, uint32_t remind_at)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    int idx = find_task(s_tasks, s_count, id);
    outbox_entry_t *e = idx >= 0 ? outbox_get(id, true) : NULL;
    if (e) {
        s_tasks[idx].remind_at = remind_at;
        e->rem_set = 1;
        e->rem = remind_at;
        outbox_touch(e);
    }
    xSemaphoreGive(s_mutex);

    if (idx < 0) return ESP_ERR_NOT_FOUND;
    if (!e) return ESP_ERR_NO_MEM;
    commit_local_change();
    return ESP_OK;
}

bool task_store_outbox_next(char *buf, size_t size, char *id, uint32_t *rev)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    bool found = s_outbox_count > 0;
    if (found) {
        const outbox_entry_t *e = &s_outbox[0];
        int n = snprintf(buf, size, "{\"t\":\"upd\",\"id\":\"%s\",\"rev\":%lu", e->id, (unsigned long)e->rev);
        if (e->done) n += snprintf(buf + n, size - n, ",\"done\":true");
        if (e->cmp_set) n += snprintf(buf + n, size - n, ",\"cmp\":%u", e->cmp);
        if (e->rem_set && e->rem) {
            time_t at = (time_t)e->rem;
            struct tm tm;
            gmtime_r(&at, &tm);
            n += snprintf(buf + n, size - n, ",\"rem\":\"%04d-%02d-%02dT%02d:%02d:00Z\"",
                          tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min);
        } else if (e->rem_set) {
            n += snprintf(buf + n, size - n, ",\"rem\":null");
        }
        snprintf(buf + n, size - n, "}");
        strlcpy(id, e->id, TASK_ID_LEN);
        *rev = e->rev;
    }
    xSemaphoreGive(s_mutex);
    return found;
}

void task_store_outbox_ack(const char *id, uint32_t rev, bool remove)
{
    bool removed = false;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    for (int i = 0; i < s_outbox_count; i++) {
        if (strcmp(s_outbox[i].id, id) != 0) continue;
        if (remove && s_outbox[i].rev == rev) {
            // Conserva el orden: la siguiente en enviarse es la más antigua
            memmove(&s_outbox[i], &s_outbox[i + 1], (s_outbox_count - i - 1) * sizeof(outbox_entry_t));
            s_outbox_count--;
            removed = true;
        } else if (!remove) {
            // Falla temporal: al final de la cola, para no bloquear las demás
            outbox_entry_t e = s_outbox[i];
            memmove(&s_outbox[i], &s_outbox[i + 1], (s_outbox_count - i - 1) * sizeof(outbox_entry_t));
            s_outbox[s_outbox_count - 1] = e;
        }
        break;
    }
    int left = s_outbox_count;
    xSemaphoreGive(s_mutex);
    if (removed) {
        ESP_LOGI(TAG, "Cambio de %s confirmado (rev %lu), quedan %d", id, (unsigned long)rev, left);
        outbox_save();
    }
}

int task_store_outbox_count(void)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    int n = s_outbox_count;
    xSemaphoreGive(s_mutex);
    return n;
}

int task_store_get_pending(task_t *out, int max)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    int n = s_count < max ? s_count : max;
    memcpy(out, s_tasks, n * sizeof(task_t));
    sort_by_urgency(out, n);      // la hora avanza: una tarea de hoy puede haber pasado a atrasada
    xSemaphoreGive(s_mutex);
    return n;
}

bool task_store_find(const char *id, task_t *out)
{
    bool found = false;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    for (int i = 0; i < s_count; i++) {
        if (strcmp(s_tasks[i].id, id) == 0) {
            if (out) *out = s_tasks[i];
            found = true;
            break;
        }
    }
    xSemaphoreGive(s_mutex);
    return found;
}

task_source_t task_store_source(void)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    task_source_t source = s_source;
    xSemaphoreGive(s_mutex);
    return source;
}
