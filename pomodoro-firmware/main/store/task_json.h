#pragma once
/* Parseo de la respuesta del backend al modelo del store (uso interno de task_store.c). */
#include <stddef.h>
#include "task_store.h"

/* Formato (claves cortas para el dispositivo, ver server-api/app/services/notion.py):
 *   [{"id": "<uuid>", "tsk": "Título", "sts": 3, "pri": 1, "est": 4, "cmp": 0,
 *     "dl": "2026-12-07" | "2026-12-07T15:00:00.000-05:00" | null, "cat": 2}, ...]
 * Cualquier campo puede venir null; las tareas sin id o sin título se descartan.
 *
 * Escribe hasta `max` tareas en out y devuelve cuántas, o -1 si el JSON no es un array válido. */
int task_json_parse(const char *json, size_t len, task_t *out, int max);
