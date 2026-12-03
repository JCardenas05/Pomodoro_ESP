#pragma once
/*
 * Batería LiPo de la placa: ADC1 canal 4 (GPIO5) tras un divisor 1/3. Lectura puntual
 * (unos cientos de µs); se puede llamar desde cualquier tarea, pero no a la vez desde dos.
 */
#include <stdbool.h>
#include <stdint.h>

#define BATTERY_DIVIDER   3

void battery_init(void);

/* Tensión de la batería en mV (media de varias muestras); 0 si el ADC falló. */
int battery_read_mv(void);

/* 0-100 % según la curva de descarga típica de una LiPo de 1 celda. */
int battery_percent(int mv);
