#pragma once
/*
 * Ajustes del dispositivo (fase 7), guardados en NVS (namespace "focus", clave "settings").
 * settings_init() en app_main antes de crear lvgl_task; después solo lvgl_task los lee y cambia.
 */
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint8_t brightness;        // brillo de la pantalla activa, 10-100 %
    uint16_t dim_after_s;      // atenuar tras esta inactividad; 0 = nunca
    uint16_t off_after_s;      // apagar tras esta inactividad; 0 = nunca (durante un enfoque solo atenúa)
    uint8_t focus_min;         // duración del enfoque
    uint8_t short_break_min;
    uint8_t long_break_min;
    uint8_t flip_to_pause;     // boca abajo: pausa el enfoque y apaga la pantalla
} settings_t;

void settings_init(void);
const settings_t *settings_get(void);

/* Reemplaza los ajustes y los guarda en NVS (solo si cambiaron). */
void settings_set(const settings_t *s);
