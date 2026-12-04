#pragma once
/*
 * Temperatura actual desde Open-Meteo (sin clave), consultada cada 15 min por su propia tarea.
 * Cada lectura nueva publica UI_EVENT_WEATHER; la UI la lee con weather_get().
 */
#include <stdbool.h>

/* Arranca la tarea (después de conectar el WiFi). lat/lon decimales como texto. */
void weather_start(const char *lat, const char *lon);

/* false si aún no hay lectura (o la última tiene más de 2 h). */
bool weather_get(float *temp_c, int *wmo_code);
