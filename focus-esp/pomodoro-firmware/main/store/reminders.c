#include "reminders.h"
#include <string.h>
#include "esp_log.h"
#include "nvs.h"

static const char *TAG = "REMIND";

#define NVS_NAMESPACE     "focus"
#define NVS_KEY           "remind"
#define REMIND_MAGIC      0x52454D31  // "REM1"
#define REMIND_VERSION    2           // subir al cambiar rem_entry_t
#define REMIND_MAX        STORE_MAX_TASKS
#define STALE_SEC         (12 * 3600) // un aviso que nunca sonó y venció hace más: se omite

typedef enum {
    REM_WAITING,       // programado (o pospuesto) y aún no sonó
    REM_RINGING,       // sonó y no se atendió
    REM_ATTENDED,      // atendido: no vuelve a sonar mientras la fecha no cambie
} rem_state_t;

typedef struct {
    char id[TASK_ID_LEN];
    uint32_t base_date;    // fecha límite y recordatorio con los que se calculó
    int16_t base_min;      // (para detectar cambios en Notion)
    uint32_t base_rem;
    uint8_t state;         // rem_state_t
    uint8_t shows;         // veces que bajó el banner desde la última programación
    uint8_t snoozed;
    uint32_t fire_at;      // hora del aviso (epoch)
    uint32_t last_shown;   // última vez que bajó el banner (epoch)
} rem_entry_t;

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t entry_size;
    uint32_t count;
} rem_header_t;

typedef struct {
    rem_header_t hdr;
    rem_entry_t entries[REMIND_MAX];
} rem_blob_t;

static rem_blob_t s_blob;                 // búfer de NVS (estático: fuera de la pila de lvgl_task)
static rem_entry_t s_entries[REMIND_MAX];
static int s_count;
static task_t s_tasks[STORE_MAX_TASKS];   // copia de trabajo de las pendientes

/* ------------------------------------------------------------------ */
/* NVS                                                                 */
/* ------------------------------------------------------------------ */

static void save(void)
{
    rem_blob_t *blob = &s_blob;
    blob->hdr = (rem_header_t){ REMIND_MAGIC, REMIND_VERSION, sizeof(rem_entry_t), (uint32_t)s_count };
    memcpy(blob->entries, s_entries, s_count * sizeof(rem_entry_t));
    size_t size = sizeof(rem_header_t) + s_count * sizeof(rem_entry_t);

    nvs_handle_t nvs;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &nvs);
    if (err == ESP_OK) {
        err = nvs_set_blob(nvs, NVS_KEY, blob, size);
        if (err == ESP_OK) err = nvs_commit(nvs);
        nvs_close(nvs);
    }
    if (err != ESP_OK) ESP_LOGW(TAG, "No se pudo guardar: %s", esp_err_to_name(err));
}

void reminders_init(void)
{
    nvs_handle_t nvs;
    if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &nvs) != ESP_OK) return;
    rem_blob_t *blob = &s_blob;
    size_t size = sizeof(*blob);
    if (nvs_get_blob(nvs, NVS_KEY, blob, &size) == ESP_OK && size >= sizeof(rem_header_t)) {
        const rem_header_t *h = &blob->hdr;
        if (h->magic == REMIND_MAGIC && h->version == REMIND_VERSION &&
            h->entry_size == sizeof(rem_entry_t) && h->count <= REMIND_MAX &&
            size == sizeof(rem_header_t) + h->count * sizeof(rem_entry_t)) {
            s_count = (int)h->count;
            memcpy(s_entries, blob->entries, s_count * sizeof(rem_entry_t));
            ESP_LOGI(TAG, "%d avisos cargados, %d pendientes", s_count, reminders_pending_count());
        } else {
            ESP_LOGW(TAG, "Avisos guardados de otra versión: se ignoran");
        }
    }
    nvs_close(nvs);
}

/* ------------------------------------------------------------------ */

static time_t local_time(uint32_t date, int minutes)
{
    struct tm tm = {
        .tm_year = (int)(date / 10000) - 1900,
        .tm_mon = (int)(date / 100 % 100) - 1,
        .tm_mday = (int)(date % 100),
        .tm_hour = minutes / 60,
        .tm_min = minutes % 60,
        .tm_isdst = -1,
    };
    return mktime(&tm);
}

static rem_entry_t *find_entry(const char *id)
{
    for (int i = 0; i < s_count; i++) {
        if (strcmp(s_entries[i].id, id) == 0) return &s_entries[i];
    }
    return NULL;
}

static void remove_entry(rem_entry_t *e)
{
    *e = s_entries[--s_count];
}

static const task_t *find_task(const char *id, int n)
{
    for (int i = 0; i < n; i++) {
        if (strcmp(s_tasks[i].id, id) == 0) return &s_tasks[i];
    }
    return NULL;
}

static rem_entry_t *new_entry(const task_t *t)
{
    if (s_count >= REMIND_MAX) return NULL;
    rem_entry_t *e = &s_entries[s_count++];
    memset(e, 0, sizeof(*e));
    strlcpy(e->id, t->id, sizeof(e->id));
    e->base_date = t->due_date;
    e->base_min = t->due_minutes;
    e->base_rem = t->remind_at;
    return e;
}

/* Mantiene una entrada por tarea pendiente con hora (o pospuesta). Devuelve si cambió algo. */
static bool sync_entries(int n, time_t now)
{
    bool dirty = false;
    for (int i = 0; i < s_count; ) {          // tareas que ya no están pendientes
        if (!find_task(s_entries[i].id, n)) {
            remove_entry(&s_entries[i]);
            dirty = true;
            continue;
        }
        i++;
    }
    for (int i = 0; i < n; i++) {
        const task_t *t = &s_tasks[i];
        rem_entry_t *e = find_entry(t->id);
        if (e && (e->base_date != t->due_date || e->base_min != t->due_minutes ||
                  e->base_rem != t->remind_at)) {
            ESP_LOGI(TAG, "La fecha de \"%s\" cambió: se recalcula el aviso", t->title);
            remove_entry(e);
            e = NULL;
            dirty = true;
        }
        bool has_due_time = t->due_date != 0 && t->due_minutes >= 0;
        if (e || (!t->remind_at && !has_due_time)) continue;

        e = new_entry(t);
        if (!e) break;
        e->fire_at = t->remind_at ? t->remind_at : (uint32_t)local_time(t->due_date, t->due_minutes);
        if ((int64_t)now - e->fire_at > REMIND_GRACE_MIN * 60) e->state = REM_ATTENDED;   // ya pasó
        dirty = true;
    }
    return dirty;
}

bool reminders_poll(bool focus_running, task_t *out)
{
    if (task_today(NULL) == 0) return false;   // sin hora real
    if (task_store_source() == TASK_SOURCE_NONE) return false;
    time_t now = time(NULL);
    int n = task_store_get_pending(s_tasks, STORE_MAX_TASKS);
    bool dirty = sync_entries(n, now);

    rem_entry_t *best = NULL;
    time_t best_at = 0;
    for (int i = 0; i < s_count; i++) {
        rem_entry_t *e = &s_entries[i];
        if (e->state == REM_ATTENDED || e->shows >= REMIND_MAX_SHOWS) continue;
        time_t at = e->shows == 0 ? (time_t)e->fire_at : (time_t)e->last_shown + REMIND_REPEAT_MIN * 60;
        if (now < at) continue;
        if (e->shows == 0 && now - (time_t)e->fire_at > STALE_SEC) {   // el equipo estuvo apagado
            e->state = REM_ATTENDED;
            dirty = true;
            continue;
        }
        const task_t *t = find_task(e->id, n);
        if (!t) continue;
        if (focus_running && t->priority != TASK_PRIORITY_HIGH) continue;   // espera al descanso
        if (!best || at < best_at) {
            best = e;
            best_at = at;
        }
    }

    bool fire = best != NULL;
    if (fire) {
        best->state = REM_RINGING;
        best->shows++;
        best->last_shown = (uint32_t)now;
        *out = *find_task(best->id, n);
        ESP_LOGI(TAG, "Aviso: \"%s\" (%d de %d)", out->title, best->shows, REMIND_MAX_SHOWS);
        dirty = true;
    }
    if (dirty) save();
    return fire;
}

void reminders_attended(const char *id)
{
    rem_entry_t *e = find_entry(id);
    if (!e || e->state == REM_ATTENDED) return;
    e->state = REM_ATTENDED;
    e->snoozed = 0;
    save();
}

void reminders_snooze(const char *id, time_t until)
{
    until = until / 60 * 60;                       // Notion guarda minutos
    if (task_store_set_reminder(id, (uint32_t)until) != ESP_OK) return;   // también va a Notion
    task_t t;
    if (!task_store_find(id, &t)) return;
    rem_entry_t *e = find_entry(id);
    if (!e) e = new_entry(&t);
    if (!e) return;
    e->base_rem = t.remind_at;                     // ya no cuenta como cambio de Notion
    e->state = REM_WAITING;
    e->shows = 0;
    e->snoozed = 1;
    e->fire_at = (uint32_t)until;
    ESP_LOGI(TAG, "\"%s\" pospuesta %d min", t.title, (int)((until - time(NULL) + 59) / 60));
    save();
}

time_t reminders_tomorrow(const task_t *t)
{
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    int minutes = t->due_minutes >= 0 ? t->due_minutes : REMIND_MORNING_MIN;
    tm.tm_mday += 1;
    tm.tm_hour = minutes / 60;
    tm.tm_min = minutes % 60;
    tm.tm_sec = 0;
    tm.tm_isdst = -1;
    return mktime(&tm);
}

int reminders_pending_count(void)
{
    int n = 0;
    for (int i = 0; i < s_count; i++) {
        if (s_entries[i].state == REM_RINGING) n++;
    }
    return n;
}

bool reminders_latest_pending(task_t *out)
{
    rem_entry_t *latest = NULL;
    for (int i = 0; i < s_count; i++) {
        rem_entry_t *e = &s_entries[i];
        if (e->state == REM_RINGING && (!latest || e->last_shown > latest->last_shown)) latest = e;
    }
    return latest && task_store_find(latest->id, out);
}

bool reminders_get(const char *id, reminder_info_t *out)
{
    rem_entry_t *e = find_entry(id);
    if (!e || e->state == REM_ATTENDED) return false;
    out->at = (time_t)e->fire_at;
    out->snoozed = e->snoozed;
    out->ringing = e->state == REM_RINGING;
    return true;
}
