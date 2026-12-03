#pragma once
/*
 * Energía de la pantalla (fase 7), solo desde lvgl_task:
 *  - Atenúa y apaga la luz tras la inactividad de settings (durante un enfoque solo atenúa).
 *  - Con la pantalla apagada, el primer toque solo la enciende (no llega a la UI).
 *  - Boca abajo (IMU, si "flip_to_pause"): pausa el enfoque y apaga; boca arriba: enciende y
 *    reanuda lo que pausó.
 *  - Lee la batería cada 30 s y la publica en la pantalla Hoy y en Ajustes.
 */
#include <stdbool.h>

void power_init(void);           // después de gui_init y del primer frame: enciende la luz
void power_wake(void);           // aviso, fin de intervalo…: enciende si estaba atenuada/apagada
void power_settings_changed(void);
bool power_screen_off(void);

/* Última lectura: mv = 0 si no hay batería (o no se pudo leer). */
void power_battery(int *mv, int *percent);
