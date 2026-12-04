#include "task_json.h"
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "cJSON.h"
#include "esp_log.h"

static const char *TAG = "TASK_JSON";

/* Si el recorte a tamaño fijo partió un carácter UTF-8 multibyte (p. ej. "é"), lo quita entero */
static void utf8_trim_partial(char *s)
{
    size_t len = strlen(s);
    size_t i = len;
    while (i > 0 && ((unsigned char)s[i - 1] & 0xC0) == 0x80) i--;     // bytes de continuación
    if (i == 0) return;
    unsigned char lead = (unsigned char)s[i - 1];
    size_t need = (lead & 0x80) == 0 ? 1 : (lead & 0xE0) == 0xC0 ? 2 : (lead & 0xF0) == 0xE0 ? 3 : 4;
    if (len - (i - 1) < need) s[i - 1] = '\0';
}

static uint8_t get_u8(const cJSON *obj, const char *key)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(obj, key);
    if (!cJSON_IsNumber(item)) return 0;
    double v = item->valuedouble;
    if (v < 0) return 0;
    if (v > 255) return 255;
    return (uint8_t)v;
}

#define DATE_ONLY_REMIND_MIN  (9 * 60)   // un recordatorio sin hora avisa a las 9:00

/* Días desde 1970-01-01 de una fecha del calendario gregoriano (algoritmo de H. Hinnant) */
static int64_t days_from_civil(int y, int m, int d)
{
    y -= m <= 2;
    int era = (y >= 0 ? y : y - 399) / 400;
    int yoe = y - era * 400;
    int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return (int64_t)era * 146097 + doe - 719468;
}

typedef struct {
    int y, m, d;
    bool has_time;
    time_t epoch;          // instante (solo si has_time)
} iso_date_t;

/* ISO 8601 de Notion: "AAAA-MM-DD", o con hora "AAAA-MM-DDTHH:MM[:SS[.mmm]][Z|±HH:MM]".
 * Con desfase se convierte a instante absoluto; sin desfase la hora se toma como local. */
static bool parse_iso(const char *str, iso_date_t *out)
{
    memset(out, 0, sizeof(*out));
    int pos = 0;
    if (sscanf(str, "%4d-%2d-%2d%n", &out->y, &out->m, &out->d, &pos) != 3 ||
        out->y < 2000 || out->m < 1 || out->m > 12 || out->d < 1 || out->d > 31) {
        return false;
    }
    const char *p = str + pos;
    if (*p != 'T') return true;                  // solo fecha

    int hh, mm, ss = 0, n = 0;
    if (sscanf(p + 1, "%2d:%2d%n", &hh, &mm, &n) != 2 || hh > 23 || mm > 59) return true;
    p += 1 + n;
    if (*p == ':' && sscanf(p + 1, "%2d%n", &ss, &n) == 1) p += 1 + n;
    if (*p == '.') do { p++; } while (*p >= '0' && *p <= '9');

    if (*p == 'Z' || *p == '+' || *p == '-') {
        int off_h = 0, off_m = 0, sign = *p == '-' ? -1 : 1;
        if (*p != 'Z' && sscanf(p + 1, "%2d:%2d", &off_h, &off_m) < 1) return true;
        out->epoch = (time_t)(days_from_civil(out->y, out->m, out->d) * 86400 +
                              hh * 3600 + mm * 60 + ss - sign * (off_h * 3600 + off_m * 60));
    } else {
        struct tm tm = { .tm_year = out->y - 1900, .tm_mon = out->m - 1, .tm_mday = out->d,
                         .tm_hour = hh, .tm_min = mm, .tm_sec = ss, .tm_isdst = -1 };
        out->epoch = mktime(&tm);
    }
    out->has_time = true;
    return true;
}

/* Fecha límite → fecha y hora locales (la hora de Notion puede venir en otra zona) */
static void parse_due(const cJSON *item, task_t *t)
{
    t->due_date = 0;
    t->due_minutes = -1;
    if (!cJSON_IsString(item) || item->valuestring == NULL) return;

    iso_date_t iso;
    if (!parse_iso(item->valuestring, &iso)) {
        ESP_LOGW(TAG, "Fecha no reconocida: %s", item->valuestring);
        return;
    }
    if (!iso.has_time) {
        t->due_date = (uint32_t)(iso.y * 10000 + iso.m * 100 + iso.d);
        return;
    }
    struct tm local;
    localtime_r(&iso.epoch, &local);
    t->due_date = (uint32_t)((local.tm_year + 1900) * 10000 + (local.tm_mon + 1) * 100 + local.tm_mday);
    t->due_minutes = (int16_t)(local.tm_hour * 60 + local.tm_min);
}

static uint32_t parse_remind(const cJSON *item)
{
    if (!cJSON_IsString(item) || item->valuestring == NULL) return 0;
    iso_date_t iso;
    if (!parse_iso(item->valuestring, &iso)) {
        ESP_LOGW(TAG, "Recordatorio no reconocido: %s", item->valuestring);
        return 0;
    }
    if (!iso.has_time) {
        struct tm tm = { .tm_year = iso.y - 1900, .tm_mon = iso.m - 1, .tm_mday = iso.d,
                         .tm_hour = DATE_ONLY_REMIND_MIN / 60, .tm_min = DATE_ONLY_REMIND_MIN % 60,
                         .tm_isdst = -1 };
        iso.epoch = mktime(&tm);
    }
    return iso.epoch > 0 ? (uint32_t)(iso.epoch / 60 * 60) : 0;   // al minuto
}

int task_json_parse(const char *json, size_t len, task_t *out, int max)
{
    cJSON *root = cJSON_ParseWithLength(json, len);
    if (root == NULL || !cJSON_IsArray(root)) {
        ESP_LOGE(TAG, "La respuesta no es un array JSON");
        cJSON_Delete(root);
        return -1;
    }

    int count = 0, skipped = 0;
    const cJSON *item;
    cJSON_ArrayForEach(item, root) {
        if (count >= max) {
            skipped++;
            continue;
        }
        const cJSON *id = cJSON_GetObjectItemCaseSensitive(item, "id");
        const cJSON *title = cJSON_GetObjectItemCaseSensitive(item, "tsk");
        if (!cJSON_IsString(id) || !id->valuestring || !id->valuestring[0] ||
            !cJSON_IsString(title) || !title->valuestring || !title->valuestring[0]) {
            skipped++;
            continue;
        }

        task_t *t = &out[count];
        memset(t, 0, sizeof(*t));
        strlcpy(t->id, id->valuestring, sizeof(t->id));
        strlcpy(t->title, title->valuestring, sizeof(t->title));
        utf8_trim_partial(t->title);
        t->status = get_u8(item, "sts");
        t->priority = get_u8(item, "pri");
        t->category = get_u8(item, "cat");
        t->pomodoros_est = get_u8(item, "est");
        t->pomodoros_done = get_u8(item, "cmp");
        t->uses_pomodoro = (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(item, "pom")) || get_u8(item, "pom")) ? 1 : 0;
        parse_due(cJSON_GetObjectItemCaseSensitive(item, "dl"), t);
        t->remind_at = parse_remind(cJSON_GetObjectItemCaseSensitive(item, "rem"));
        count++;
    }
    cJSON_Delete(root);

    if (skipped) ESP_LOGW(TAG, "%d tareas descartadas (sin id/título o fuera de capacidad)", skipped);
    return count;
}
